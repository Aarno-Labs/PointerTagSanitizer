; RUN: %opt_ptsan -ptsan-instrumented-libc -ptsan-stop-after=discovery %s | FileCheck %s
; RUN: %opt_ptsan -ptsan-instrumented-libc -ptsan-32-bit-ids -ptsan-strict-mode %s -o /dev/null
; RUN: %opt_ptsan -mtriple=x86_64-unknown-linux-musl -ptsan-instrumented-libc -ptsan-stop-after=discovery %s | FileCheck %s --check-prefix=MUSL

; Hidden assembly entry points bypass ELF interposition. Forward the encoded
; pointers to the same checked implementations used for public string calls.
target datalayout = "e-p:64:64"
target triple = "x86_64-unknown-linux-gnu"
declare i64 @__GI_strlen(ptr)
declare i32 @__GI_strncmp(ptr, ptr, i64)
declare ptr @__GI_strrchr(ptr, i32)
declare ptr @__GI___strchrnul(ptr, i32)
declare ptr @__GI_memcpy(ptr, ptr, i64)

define ptr @strings(ptr %a, ptr %b) {
  %len = call i64 @__GI_strlen(ptr %a)
  %cmp = call i32 @__GI_strncmp(ptr %a, ptr %b, i64 %len)
  %end = call ptr @__GI_strrchr(ptr %a, i32 %cmp)
  %nul = call ptr @__GI___strchrnul(ptr %end, i32 0)
  %copy = call ptr @__GI_memcpy(ptr %b, ptr %a, i64 %len)
  ret ptr %nul
}
; Musl selects instrumented libc implicitly. An explicit flag must still use
; musl's runtime, which does not provide wrappers for glibc's hidden aliases.
; MUSL-LABEL: define ptr @strings(
; MUSL: call i64 @__GI_strlen(
; CHECK-LABEL: define ptr @strings(
; CHECK: %len = call i64 @__wrap_strlen(ptr %a)
; CHECK-NEXT: %cmp = call i32 @__wrap_strncmp(ptr %a, ptr %b, i64 %len)
; CHECK-NEXT: %end = call ptr @__wrap_strrchr(ptr %a, i32 %cmp)
; CHECK-NEXT: %nul = call ptr @__wrap___strchrnul(ptr %end, i32 0)
; CHECK-NEXT: %copy = call ptr @__wrap_memcpy(ptr %b, ptr %a, i64 %len)

; The private floating-point helpers have no __GI_ alias or public symbol.
declare hidden i64 @__mpn_lshift(ptr, ptr, i64, i32)
declare hidden i32 @__GI___wmemcmp(ptr, ptr, i64)
declare hidden i64 @__wcslen(ptr)
define i64 @private_assembly(ptr %a, ptr %b, i64 %n) {
  %shift = call i64 @__mpn_lshift(ptr %a, ptr %b, i64 %n, i32 1)
  %cmp = call i32 @__GI___wmemcmp(ptr %a, ptr %b, i64 %n)
  %len = call i64 @__wcslen(ptr %a)
  %extended = zext i32 %cmp to i64
  %result = add i64 %shift, %extended
  ret i64 %result
}
; CHECK-LABEL: define i64 @private_assembly(
; CHECK: %shift = call i64 @__wrap___mpn_lshift(ptr %a, ptr %b, i64 %n, i32 1)
; CHECK-NEXT: %cmp = call i32 @__wrap___wmemcmp(ptr %a, ptr %b, i64 %n)
; CHECK-NEXT: %len = call i64 @__wrap___wcslen(ptr %a)
