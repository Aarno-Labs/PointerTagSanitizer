; RUN: %opt_ptsan -ptsan-stop-after=discovery %s | FileCheck %s
; RUN: %opt_ptsan_id32_strict %s -o /dev/null
; RUN: %opt_ptsan -mtriple=x86_64-unknown-linux-musl -ptsan-stop-after=discovery %s | FileCheck %s --check-prefix=NATIVE
; RUN: %opt_ptsan_wrappers -ptsan-stop-after=discovery %s | FileCheck %s --check-prefix=NATIVE

; Hidden glibc aliases need both a native buffer and the same stack-ID
; checkpoint as their public assembly entry points.
target datalayout = "e-p:64:64"
target triple = "x86_64-unknown-linux-gnu"

declare i32 @__GI__setjmp(ptr) nounwind returns_twice
declare i32 @__GI___sigsetjmp(ptr, i32) nounwind returns_twice

define i32 @hidden_setjmp(ptr %env) nounwind {
  %result = call i32 @__GI__setjmp(ptr %env)
  ret i32 %result
}
; NATIVE-LABEL: define i32 @hidden_setjmp(
; NATIVE-NEXT: %result = call i32 @__GI__setjmp(ptr %env)
; CHECK-LABEL: define i32 @hidden_setjmp(
; CHECK: [[RAW:%.*]] = call ptr @__ptsan_strip(ptr %env)
; CHECK-NEXT: call void (...) @__ptsan_setjmp()
; CHECK-NEXT: %result = call i32 @__GI__setjmp(ptr [[RAW]])

define i32 @hidden_sigsetjmp(ptr %env, i32 %save_mask) nounwind {
  %result = call i32 @__GI___sigsetjmp(ptr %env, i32 %save_mask)
  ret i32 %result
}
; CHECK-LABEL: define i32 @hidden_sigsetjmp(
; CHECK: [[RAW:%.*]] = call ptr @__ptsan_strip(ptr %env)
; CHECK-NEXT: call void (...) @__ptsan_setjmp()
; CHECK-NEXT: %result = call i32 @__GI___sigsetjmp(ptr [[RAW]], i32 %save_mask)
