; RUN: %opt_ptsan -ptsan-stop-after=discovery %s | FileCheck %s
; RUN: %opt_ptsan_id32_strict %s -o /dev/null
; RUN: %opt_ptsan -mtriple=x86_64-unknown-linux-musl -ptsan-stop-after=discovery %s | FileCheck %s --check-prefix=PRIVATE
; RUN: %opt_ptsan_wrappers -ptsan-stop-after=discovery %s | FileCheck %s --check-prefix=PRIVATE

; Hidden assembly entry points bypass ELF interposition. Forward the encoded
; pointers to the same checked implementations used for public string calls.
target datalayout = "e-p:64:64"
target triple = "x86_64-unknown-linux-gnu"
declare i64 @__GI_strlen(ptr)
declare i32 @__GI_strncmp(ptr, ptr, i64)
declare ptr @__GI_strrchr(ptr, i32)
declare ptr @__GI_strstr(ptr, ptr)
declare ptr @__GI___strchrnul(ptr, i32)
declare ptr @__GI_memcpy(ptr, ptr, i64)

define ptr @strings(ptr %a, ptr %b) {
  %len = call i64 @__GI_strlen(ptr %a)
  %cmp = call i32 @__GI_strncmp(ptr %a, ptr %b, i64 %len)
  %end = call ptr @__GI_strrchr(ptr %a, i32 %cmp)
  %nul = call ptr @__GI___strchrnul(ptr %end, i32 0)
  %match = call ptr @__GI_strstr(ptr %nul, ptr %b)
  %copy = call ptr @__GI_memcpy(ptr %b, ptr %a, i64 %len)
  ret ptr %match
}
; PRIVATE-LABEL: define ptr @strings(
; PRIVATE: call i64 @__GI_strlen(
; PRIVATE: call ptr @__GI_memcpy(
; CHECK-LABEL: define ptr @strings(
; CHECK: %len = call i64 @__wrap_strlen(ptr %a)
; CHECK-NEXT: %cmp = call i32 @__wrap_strncmp(ptr %a, ptr %b, i64 %len)
; CHECK-NEXT: %end = call ptr @__wrap_strrchr(ptr %a, i32 %cmp)
; CHECK-NEXT: %nul = call ptr @__wrap___strchrnul(ptr %end, i32 0)
; CHECK-NEXT: %match = call ptr @__wrap_strstr(ptr %nul, ptr %b)
; CHECK-NEXT: %copy = call ptr @__wrap_memcpy(ptr %b, ptr %a, i64 %len)

; The private floating-point helpers have no __GI_ alias or public symbol.
declare hidden i64 @__mpn_lshift(ptr, ptr, i64, i32)
declare hidden i32 @__GI___wmemcmp(ptr, ptr, i64)
declare hidden i64 @__wcslen(ptr)
declare hidden i64 @__wcsnlen(ptr, i64)
declare hidden i64 @__GI_wcsnlen(ptr, i64)
define i64 @private_assembly(ptr %a, ptr %b, i64 %n) {
  %shift = call i64 @__mpn_lshift(ptr %a, ptr %b, i64 %n, i32 1)
  %cmp = call i32 @__GI___wmemcmp(ptr %a, ptr %b, i64 %n)
  %len = call i64 @__wcslen(ptr %a)
  %nlen = call i64 @__wcsnlen(ptr %a, i64 %n)
  %hidden_nlen = call i64 @__GI_wcsnlen(ptr %a, i64 %n)
  %extended = zext i32 %cmp to i64
  %result = add i64 %shift, %extended
  %result2 = add i64 %result, %nlen
  %result3 = add i64 %result2, %hidden_nlen
  ret i64 %result3
}
; PRIVATE-LABEL: define i64 @private_assembly(
; PRIVATE: call i64 @__mpn_lshift(
; PRIVATE: call i32 @__GI___wmemcmp(
; PRIVATE: call i64 @__wcslen(
; PRIVATE: call i64 @__wcsnlen(
; PRIVATE: call i64 @__GI_wcsnlen(
; CHECK-LABEL: define i64 @private_assembly(
; CHECK: %shift = call i64 @__wrap___mpn_lshift(ptr %a, ptr %b, i64 %n, i32 1)
; CHECK-NEXT: %cmp = call i32 @__wrap___wmemcmp(ptr %a, ptr %b, i64 %n)
; CHECK-NEXT: %len = call i64 @__wrap___wcslen(ptr %a)
; CHECK-NEXT: %nlen = call i64 @__wrap___wcsnlen(ptr %a, i64 %n)
; CHECK-NEXT: %hidden_nlen = call i64 @__wrap_wcsnlen(ptr %a, i64 %n)

; glibc's installed string.h declares __mempcpy for application use.
declare ptr @__mempcpy(ptr, ptr, i64)
define ptr @public_alias(ptr %dst, ptr %src, i64 %n) {
  %result = call ptr @__mempcpy(ptr %dst, ptr %src, i64 %n)
  ret ptr %result
}
; PRIVATE-LABEL: define ptr @public_alias(
; PRIVATE: call ptr @__mempcpy(ptr %dst, ptr %src, i64 %n)
; CHECK-LABEL: define ptr @public_alias(
; CHECK: call ptr @__wrap___mempcpy(ptr %dst, ptr %src, i64 %n)
