// REQUIRES: x86_64-target-arch
// RUN: %clang_ptsan_plain -O2 -fno-discard-value-names -S -emit-llvm %s -o - | FileCheck %s
// RUN: %clang_ptsan_id32_plain -O2 -fno-discard-value-names -S -emit-llvm %s -o - | FileCheck %s
// RUN: %clang_ptsan_id32_strict -O2 -fno-discard-value-names -S -emit-llvm %s -o - | FileCheck %s
// RUN: %clang_ptsan_plain -O2 -mllvm -ptsan-lam -fno-discard-value-names -S -emit-llvm %s -o - | FileCheck %s
// RUN: %clang_ptsan -O2 -mllvm -ptsan-strip-ptrtoint -mllvm -ptsan-runtime-validate-arith -fno-discard-value-names -S -emit-llvm %s -o - | FileCheck %s --check-prefixes=CHECK,VALIDATE
// RUN: %clang_strip -O2 -fno-discard-value-names -S -emit-llvm %s -o - | FileCheck %s --check-prefixes=CHECK,STRIP
// RUN: %clang_strip -O2 -fsanitize-ptsan-32-bit-ids -fno-discard-value-names -S -emit-llvm %s -o - | FileCheck %s --check-prefixes=CHECK,STRIP

// FS/GS addresses are offsets, including potentially negative offsets; they
// must not be decoded as PTSan IDs or checked against linear-address bounds.
// The ordinary pointers stored in this memory still retain their tags.
typedef int __attribute__((address_space(257))) fs_int;
typedef int __attribute__((address_space(256))) gs_int;
typedef int * __attribute__((address_space(257))) fs_pointer;

int fs_load(fs_int *p) { return *p; }
// CHECK-LABEL: define {{.*}}@fs_load(
// VALIDATE: call void @ptsan_validate_function_start()
// CHECK-NOT: ptsan
// CHECK: load i32, ptr addrspace(257) %p
// CHECK-NOT: ptsan
// CHECK: ret i32

// glibc's rseq access adds a field offset to a possibly negative FS offset.
// ID32's GEP rewriting must preserve the segment-relative integer bits too.
struct pair { int first, second; };
typedef struct pair __attribute__((address_space(257))) fs_pair;
int fs_offset_load(long offset) {
  return ((volatile fs_pair *)offset)->second;
}
// CHECK-LABEL: define {{.*}}@fs_offset_load(
// VALIDATE: call void @ptsan_validate_function_start()
// CHECK-NOT: ptsan
// CHECK: inttoptr i64 %offset to ptr addrspace(257){{.*}}
// CHECK-NOT: ptsan
// CHECK: getelementptr {{.*}}ptr addrspace(257){{.*}}
// CHECK-NOT: ptsan
// CHECK: load volatile i32, ptr addrspace(257)
// CHECK-NOT: ptsan
// CHECK: ret i32

void fs_store(fs_int *p, int value) { *p = value; }
// CHECK-LABEL: define {{.*}}@fs_store(
// VALIDATE: call void @ptsan_validate_function_start()
// CHECK-NOT: ptsan
// CHECK: store i32 %value, ptr addrspace(257) %p
// CHECK-NOT: ptsan
// CHECK: ret void

int gs_atomic(gs_int *p, int value) { return __sync_fetch_and_add(p, value); }
// CHECK-LABEL: define {{.*}}@gs_atomic(
// VALIDATE: call void @ptsan_validate_function_start()
// CHECK-NOT: ptsan
// CHECK: atomicrmw add ptr addrspace(256) %p, i32 %value
// CHECK-NOT: ptsan
// CHECK: ret i32

int fs_cas(fs_int *p, int old, int value) {
  return __sync_val_compare_and_swap(p, old, value);
}
// CHECK-LABEL: define {{.*}}@fs_cas(
// VALIDATE: call void @ptsan_validate_function_start()
// CHECK-NOT: ptsan
// CHECK: cmpxchg ptr addrspace(257) %p, i32 %old, i32 %value
// CHECK-NOT: ptsan
// CHECK: ret i32

unsigned long fs_high_bits(fs_int *p) { return (unsigned long)p >> 48; }
// CHECK-LABEL: define {{.*}}@fs_high_bits(
// VALIDATE: call void @ptsan_validate_function_start()
// CHECK-NOT: ptsan
// CHECK: ptrtoint ptr addrspace(257) %p to i64
// CHECK-NOT: ptsan
// CHECK: lshr i64 {{.*}}, 48
// CHECK-NOT: ptsan
// CHECK: ret i64

int fs_compare(fs_int *a, fs_int *b) { return a < b; }
// CHECK-LABEL: define {{.*}}@fs_compare(
// VALIDATE: call void @ptsan_validate_function_start()
// CHECK-NOT: ptsan
// CHECK: icmp ult ptr addrspace(257) %a, %b
// CHECK-NOT: ptsan
// CHECK: ret i32

long fs_distance(fs_int *a, fs_int *b) { return (long)a - (long)b; }
// CHECK-LABEL: define {{.*}}@fs_distance(
// VALIDATE: call void @ptsan_validate_function_start()
// CHECK-NOT: ptsan
// CHECK: sub {{.*}}i64
// CHECK-NOT: ptsan
// CHECK: ret i64

void fs_store_pointer(fs_pointer *slot, int *value) { *slot = value; }
// CHECK-LABEL: define {{.*}}@fs_store_pointer(
// VALIDATE: call void @ptsan_validate_function_start()
// CHECK-NOT: ptsan
// CHECK: store ptr %value, ptr addrspace(257) %slot
// CHECK-NOT: ptsan
// CHECK: ret void

int fs_load_pointer(fs_pointer *slot) { return **slot; }
// CHECK-LABEL: define {{.*}}@fs_load_pointer(
// CHECK: load ptr, ptr addrspace(257) %slot
// STRIP: ptrtoint ptr
// CHECK: load i32, ptr
// CHECK: ret i32

// Keep this separate from the strip-only checks: the pointer read from FS must
// still receive an ordinary bounds check in the full instrumentation modes.
// RUN: %clang_ptsan_plain -O2 -S -emit-llvm %s -o - | FileCheck %s --check-prefix=BOUNDS
// RUN: %clang_ptsan_id32_plain -O2 -S -emit-llvm %s -o - | FileCheck %s --check-prefix=BOUNDS
// BOUNDS-LABEL: define {{.*}}@fs_load_pointer(
// BOUNDS: @ptsan_bounds
// BOUNDS: @ptsan_complain

// RUN: %clang_ptsan_plain -O2 -fopenmp -S -emit-llvm %s -o - | FileCheck %s --check-prefix=OMP
// RUN: %clang_ptsan_id32_plain -O2 -fopenmp -S -emit-llvm %s -o - | FileCheck %s --check-prefix=OMP
#ifdef _OPENMP
// OpenMP computes the dependence extent from two FS offsets with ptrtoaddr.
// The volatile base is read for each endpoint, so the subtraction survives.
extern void use_length(int);
void fs_depend(fs_int *volatile *base, int start, int length) {
#pragma omp task depend(in : (*base)[start:length])
  use_length(length);
}
// OMP-LABEL: define {{.*}}@fs_depend(
// OMP: [[END:%.*]] = ptrtoaddr ptr addrspace(257) {{.*}} to i64
// OMP: [[BEGIN:%.*]] = ptrtoaddr ptr addrspace(257) {{.*}} to i64
// OMP: sub {{(nuw )?}}i64 [[END]], [[BEGIN]]
#endif
