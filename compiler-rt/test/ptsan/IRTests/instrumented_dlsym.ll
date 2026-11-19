; RUN: %opt_ptsan_wrappers -ptsan-stop-after=discovery %s | FileCheck %s --check-prefix=NATIVE
; RUN: %opt_ptsan -ptsan-stop-after=discovery %s | FileCheck %s --check-prefix=LIBC
; RUN: %opt_ptsan -mtriple=x86_64-unknown-linux-musl -ptsan-stop-after=discovery %s | FileCheck %s --check-prefix=LIBC
; RUN: not --crash %opt_ptsan -ptsan-use-full-wrappers -ptsan-strict-mode %s -o /dev/null 2>&1 | FileCheck %s --check-prefix=STRICT
; STRICT: ptsan-use-full-wrappers is incompatible with strict mode

target datalayout = "e-p:64:64"
target triple = "x86_64-unknown-linux-gnu"

declare ptr @dlsym(ptr, ptr)

define ptr @lookup(ptr %handle, ptr %name) {
; NATIVE-LABEL: define ptr @lookup(
; NATIVE: @__ptsan_strip
; NATIVE: @__ptsan_libc_call
; NATIVE: call ptr @dlsym
; LIBC-LABEL: define ptr @lookup(
; LIBC-NOT: @__ptsan_strip
; LIBC-NOT: @__ptsan_libc_call
; LIBC: call ptr @dlsym(ptr %handle, ptr %name)
; LIBC-NOT: @__ptsan_strip
; LIBC-NOT: @__ptsan_libc_call
; LIBC: ret ptr
  %result = call ptr @dlsym(ptr %handle, ptr %name)
  ret ptr %result
}
