; RUN: %opt_ptsan -ptsan-32-bit-ids -ptsan-strict-mode -ptsan-reoptimize=false %s | FileCheck %s
; RUN: %opt_ptsan -ptsan-reoptimize=false %s | FileCheck %s

; Shared glibc printf uses relative computed-goto tables. A label is a native
; code address, like a function symbol; stripping it must preserve all bits,
; including when the shared object is loaded above 4 GB in strict ID32 mode.
target datalayout = "e-p:64:64"
target triple = "x86_64-unknown-linux-gnu"

define i32 @computed_goto(i1 %other) {
entry:
  %offset = select i1 %other, i64 sub (i64 ptrtoint (ptr blockaddress(@computed_goto, %second) to i64), i64 ptrtoint (ptr blockaddress(@computed_goto, %first) to i64)), i64 0
  %destination = getelementptr i8, ptr blockaddress(@computed_goto, %first), i64 %offset
  indirectbr ptr %destination, [label %first, label %second]
first:
  ret i32 0
second:
  ret i32 1
}
; CHECK-LABEL: define i32 @computed_goto(
; CHECK: %destination = getelementptr i8, ptr blockaddress(@computed_goto, %first), i64 %offset
; CHECK-NEXT: indirectbr ptr %destination,
