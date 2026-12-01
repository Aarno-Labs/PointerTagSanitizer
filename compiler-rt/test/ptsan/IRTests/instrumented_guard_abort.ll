;
; Part of the LLVM Project, under the Apache v2.0 with LLVM Exceptions.
; See https://llvm.org/LICENSE.txt for license information.
; SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
;
; RUN: %opt_ptsan_wrappers -ptsan-stop-after=discovery %s | FileCheck %s --check-prefix=WRAPPERS
; RUN: %opt_ptsan -ptsan-stop-after=discovery %s | FileCheck %s --check-prefix=INSTR
; RUN: %opt_ptsan -mtriple=x86_64-unknown-linux-musl -ptsan-stop-after=discovery %s | FileCheck %s --check-prefix=INSTR
;
; An instrumented C++ ABI must receive the tagged guard pointer. The legacy
; path keeps stripping it for an uninstrumented C++ ABI.

target datalayout = "e-p:64:64"
target triple = "x86_64-unknown-linux-gnu"

declare void @__cxa_guard_abort(ptr)

define void @abort_guard(ptr %guard) {
; WRAPPERS-LABEL: define void @abort_guard(
; WRAPPERS: [[RAW:%.*]] = call ptr @__ptsan_strip(ptr %guard)
; WRAPPERS: call void @__cxa_guard_abort(ptr [[RAW]])
; INSTR-LABEL: define void @abort_guard(
; INSTR-NOT: @__ptsan_strip
; INSTR: call void @__cxa_guard_abort(ptr %guard)
; INSTR-NOT: @__ptsan_strip
; INSTR: ret void
entry:
  call void @__cxa_guard_abort(ptr %guard)
  ret void
}
