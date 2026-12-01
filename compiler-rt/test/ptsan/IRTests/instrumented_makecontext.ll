;
; Part of the LLVM Project, under the Apache v2.0 with LLVM Exceptions.
; See https://llvm.org/LICENSE.txt for license information.
; SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
;
; RUN: %opt_ptsan_wrappers -ptsan-stop-after=discovery %s | FileCheck %s --check-prefix=WRAPPERS
; RUN: %opt_ptsan -ptsan-stop-after=discovery %s | FileCheck %s --check-prefix=INSTR
; RUN: %opt_ptsan -mtriple=x86_64-unknown-linux-musl -ptsan-stop-after=discovery %s | FileCheck %s --check-prefix=INSTR
; RUN: %opt_ptsan -ptsan-stop-after=lowering %s | FileCheck %s --check-prefix=LOWER
; RUN: %opt_ptsan -mtriple=x86_64-unknown-linux-musl -ptsan-stop-after=lowering %s | FileCheck %s --check-prefix=LOWER
;
; The legacy path strips the context pointer and its embedded stack pointer.
; Instrumented glibc and musl providers must receive both tagged pointers.

target datalayout = "e-p:64:64"
target triple = "x86_64-unknown-linux-gnu"

declare void @makecontext(ptr, ptr, i32, ...)

define void @create(ptr %ctx, ptr %func) {
; WRAPPERS-LABEL: define void @create(
; WRAPPERS: @__ptsan_special_strip()
; WRAPPERS: @makecontext(
; INSTR-LABEL: define void @create(
; INSTR-NOT: @__ptsan_special_strip
; INSTR-NOT: @__ptsan_strip
; INSTR: @makecontext(ptr %ctx, ptr %func, i32 0)
; INSTR-NOT: @__ptsan_special_strip
; INSTR-NOT: @__ptsan_strip
; INSTR: ret void
; LOWER-LABEL: define void @create(
; LOWER-NOT: @ptsan_strip_makecontext_
; LOWER: @makecontext(ptr %ctx, ptr %func, i32 0,
; LOWER-NOT: @ptsan_strip_makecontext_
; LOWER: ret void
entry:
  call void (ptr, ptr, i32, ...) @makecontext(ptr %ctx, ptr %func, i32 0)
  ret void
}
