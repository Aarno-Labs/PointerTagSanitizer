; RUN: %opt_ptsan -ptsan-32-bit-ids -ptsan-strict-mode -ptsan-reoptimize=false %s | FileCheck %s
; RUN: %opt_ptsan -ptsan-32-bit-ids -ptsan-strict-mode -ptsan-support-indicator-bit -ptsan-reoptimize=false %s | FileCheck %s
;
; Machine stack addresses are raw observations. Do not decode or retag them
; while subtracting/comparing addresses, and do not grant them access bounds.

target triple = "x86_64-unknown-linux-gnu"
target datalayout = "e-m:e-p270:32:32-p271:32:32-p272:64:64-i64:64-f80:128-n8:16:32:64-S128"
declare ptr @llvm.stacksave.p0()
; CHECK-LABEL: define i64 @stack_distance
; CHECK: %sp = call ptr asm sideeffect "", "={rsp},~{dirflag},~{fpsr},~{flags}"()
; CHECK: %s = ptrtoint ptr %sp to i64
; CHECK: %distance = sub i64 %s,
; CHECK: ret i64 %distance
define i64 @stack_distance(ptr %base) {
  %sp = call ptr asm sideeffect "", "={rsp},~{dirflag},~{fpsr},~{flags}"()
  %s = ptrtoint ptr %sp to i64
  %b = ptrtoint ptr %base to i64
  %distance = sub i64 %s, %b
  ret i64 %distance
}
; The current frame address is native, even when the other operand is tagged.
declare ptr @llvm.frameaddress.p0(i32 immarg)
; CHECK-LABEL: define i64 @frame_distance
; CHECK: [[FRAME:%.*]] = call ptr @llvm.frameaddress.p0(i32 0)
; CHECK: [[BITS:%.*]] = ptrtoint ptr [[FRAME]] to i64
; CHECK: sub i64 [[BITS]],
define i64 @frame_distance(ptr %base) {
  %frame = call ptr @llvm.frameaddress.p0(i32 0)
  %f = ptrtoint ptr %frame to i64
  %b = ptrtoint ptr %base to i64
  %distance = sub i64 %f, %b
  ret i64 %distance
}

; CHECK-LABEL: define i8 @frame_access
; CHECK: call void @ptsan_complain(i32 {{.*}}, i64 {{.*}}, i64 0,
define i8 @frame_access() {
  %frame = call ptr @llvm.frameaddress.p0(i32 0)
  %byte = load volatile i8, ptr %frame
  ret i8 %byte
}

; CHECK-LABEL: define i1 @frame_select
; CHECK: %frame = call ptr asm sideeffect "", "={rsp}"()
; CHECK: %choice = select i1 %condition, ptr %frame,
; CHECK: %cmp = icmp ult ptr %choice, %frame
; CHECK: ret i1 %cmp
define i1 @frame_select(ptr %p, i1 %condition) {
  %frame = call ptr asm sideeffect "", "={rsp}"()
  %choice = select i1 %condition, ptr %frame, ptr %p
  %cmp = icmp ult ptr %choice, %frame
  ret i1 %cmp
}
; CHECK-LABEL: define i8 @stack_access
; CHECK: call void @ptsan_complain(i32 {{.*}}, i64 {{.*}}, i64 0,
; CHECK: load volatile i8, ptr %sp
; CHECK: ret i8 %byte
define i8 @stack_access() {
  %sp = call ptr asm sideeffect "", "={rsp}"()
  %byte = load volatile i8, ptr %sp
  ret i8 %byte
}
; Ordinary asm may return encoded pointers: it still needs decoding.
; CHECK-LABEL: define i64 @ordinary_asm
; CHECK: %v = ptrtoint ptr %value to i64
; CHECK: %v.id = lshr i64 %v, 32
; CHECK: trunc i64 %v to i32
; CHECK: ret i64 %distance
define i64 @ordinary_asm(ptr %p, ptr %base) {
  %value = call ptr asm "", "=r,0"(ptr %p)
  %v = ptrtoint ptr %value to i64
  %b = ptrtoint ptr %base to i64
  %distance = sub i64 %v, %b
  ret i64 %distance
}

; Stack-save/restore cookies retain their existing opaque representation.
; CHECK-LABEL: define void @restore_cookie
; CHECK: %saved = call ptr @llvm.stacksave.p0()
; CHECK-NOT: ptrtoint ptr %saved
; CHECK: call void @llvm.stackrestore.p0(ptr %saved)
; CHECK: ret void
declare void @llvm.stackrestore.p0(ptr)
declare void @opaque()
define void @restore_cookie() {
  %saved = call ptr @llvm.stacksave.p0()
  call void @opaque()
  call void @llvm.stackrestore.p0(ptr %saved)
  ret void
}
