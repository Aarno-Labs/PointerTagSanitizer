; RUN: %opt_ptsan -ptsan-instrumented-libc -ptsan-reoptimize=false %s | FileCheck %s
; RUN: %opt_ptsan -ptsan-instrumented-libc -ptsan-nochecks -ptsan-reoptimize=false %s | FileCheck %s

; CodeGenPrepare lowers unknown-size fortified calls even with nobuiltin.
; Rename before instrumentation so late lowering cannot introduce raw accesses.
target triple = "x86_64-unknown-linux-gnu"
target datalayout = "e-m:e-p270:32:32-p271:32:32-p272:64:64-i64:64-f80:128-n8:16:32:64-S128"

define ptr @copy(ptr %dest, ptr %source, i64 %size) {
; CHECK-LABEL: define ptr @copy(
; CHECK: call ptr @__wrap___memcpy_chk(
; CHECK: call ptr @__wrap___memmove_chk(
; CHECK: call ptr @__wrap___memset_chk(
; CHECK: call ptr @__wrap___mempcpy_chk(
  %a = call ptr @__memcpy_chk(ptr %dest, ptr %source, i64 %size, i64 -1) nobuiltin
  %b = call ptr @__memmove_chk(ptr %dest, ptr %source, i64 %size, i64 -1) nobuiltin
  %c = call ptr @__memset_chk(ptr %dest, i32 0, i64 %size, i64 -1) nobuiltin
  %d = call ptr @__mempcpy_chk(ptr %dest, ptr %source, i64 %size, i64 -1) nobuiltin
  ret ptr %d
}

declare ptr @__memcpy_chk(ptr, ptr, i64, i64)
declare ptr @__memmove_chk(ptr, ptr, i64, i64)
declare ptr @__memset_chk(ptr, i32, i64, i64)
declare ptr @__mempcpy_chk(ptr, ptr, i64, i64)
