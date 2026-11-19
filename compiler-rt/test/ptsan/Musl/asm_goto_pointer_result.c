// REQUIRES: x86_64-target-arch
// RUN: %ptsan_musl_strict -O1 %S/../asm_goto_pointer_result.c -o %t
// RUN: %run %t
