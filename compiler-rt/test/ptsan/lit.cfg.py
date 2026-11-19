#type: ignore
# -*- Python -*-

import os
import platform
import subprocess
import sys

# Setup config name.
# PTSan tests use shell loops, assignments, and compound redirections.
# LLVM 23 defaults to lit's internal shell; retain the native shell here.
import lit.formats
config.test_format = lit.formats.ShTest(
    execute_external=True, force_execute_external=True)

config.name = "PointerTagSanitizer" + config.name_suffix

# Setup source root.
config.test_source_root = os.path.dirname(__file__)
config.scripts_root = os.path.join(config.test_source_root, "../../lib/ptsan/scripts")


# Setup default compiler flags used with -fsanitize=ptsan option.
# Strict compile-only tests select the target's instrumented libc. Runtime
# tests that link it use the Musl or Glibc suite's configured compiler.
plain_flags = ["-fsanitize=ptsan", "-fsanitize-ptsan-use-full-wrappers"]
strict_flags = ["-fsanitize=ptsan", "-fsanitize-ptsan-strict-mode"]
clang_ptsan_cflags = plain_flags + [
    "-g", "-fsanitize-ptsan-runtime-validate",
    "-fno-discard-value-names", "-mllvm", "-ptsan-print-stats"] + [config.target_cflags]

# Unsuffixed commands always use ID16; ID32 runs opt in by name.
clang_ptsan_cxxflags = config.cxx_mode_flags + clang_ptsan_cflags
id32_flags = ["-fsanitize-ptsan-32-bit-ids", "-DPTSAN_TEST_32_BIT_IDS"]


def build_invocation(compile_flags):
    return " " + " ".join([config.clang] + compile_flags) + " "

config.substitutions.append(("%clang_raw ", config.clang))
config.substitutions.append(("%clangxx_raw ", build_invocation(config.cxx_mode_flags)))
config.substitutions.append(("%clang_ptsan_plain ", build_invocation(plain_flags)))
ir_flags = ["-g", "-fno-discard-value-names", "-S", "-emit-llvm"]
config.substitutions.append(("%clang_ptsan_plain_ir ", build_invocation(plain_flags + ir_flags)))
config.substitutions.append(("%clang_ptsan_id32_plain ",
                             build_invocation(plain_flags + id32_flags)))
config.substitutions.append(("%clang_ptsan_strict ", build_invocation(strict_flags)))
config.substitutions.append(("%clang_ptsan_id32_strict ",
                             build_invocation(strict_flags + id32_flags)))
config.substitutions.append(("%clangxx_ptsan_plain ",
                             build_invocation(config.cxx_mode_flags + plain_flags)))
strip_flags = ["-mllvm", "-ptsan-strip-ids"]
config.substitutions.append(("%clang_strip ", build_invocation(strip_flags)))
config.substitutions.append(("%clang_ptsan ", build_invocation(clang_ptsan_cflags)))
config.substitutions.append(("%clangxx_ptsan ", build_invocation(clang_ptsan_cxxflags)))
config.substitutions.append(("%clang_ptsan_id32 ",
                             build_invocation(clang_ptsan_cflags + id32_flags)))
config.substitutions.append(("%clangxx_ptsan_id32 ",
                             build_invocation(clang_ptsan_cxxflags + id32_flags)))
config.substitutions.append(
    ("%opt ", " -O2 "))
config.substitutions.append(("%exe", "a.out"))
config.substitutions.append(("%ptsan_patcher", os.path.join(config.scripts_root, "ptsan_patcher.py")))
opt_ptsan = "opt -passes='ptsan' -S "
config.substitutions.append(("%opt_ptsan ", opt_ptsan))
config.substitutions.append(("%opt_ptsan_wrappers ", opt_ptsan + "-ptsan-use-full-wrappers "))
config.substitutions.append(("%opt_ptsan_id32_strict ",
                             opt_ptsan + "-ptsan-32-bit-ids -ptsan-strict-mode "))
config.substitutions.append(("%llc", "llc "))
config.substitutions.append(("%ptsan_target_triple", config.target_triple))

# Default test suffixes.
config.suffixes = [".c", ".cpp", ".S"]
config.excludes.add('ManualTests')
config.excludes.add('Musl')
config.excludes.add('Glibc')
config.excludes.add('Inputs')
config.excludes.add('lib')

def host_supports_x86_lam_u48():
    if platform.system() != "Linux":
        return False
    if config.host_arch != "x86_64":
        return False

    probe = r"""
import ctypes
import sys

SYS_arch_prctl = 158
ARCH_GET_MAX_TAG_BITS = 0x4003

libc = ctypes.CDLL(None, use_errno=True)
max_bits = ctypes.c_ulong(0)
ret = libc.syscall(SYS_arch_prctl, ARCH_GET_MAX_TAG_BITS, ctypes.byref(max_bits))
sys.exit(0 if ret == 0 and max_bits.value >= 15 else 1)
"""

    try:
        return subprocess.run(
            [sys.executable, "-c", probe],
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
            check=False,
        ).returncode == 0
    except Exception:
        return False

if host_supports_x86_lam_u48():
    config.available_features.add("ptsan-lam-u48-runtime")

# PTSan tests are currently supported on Linux only.
if not (config.target_os in ["Linux"] and config.target_arch in ["aarch64", "x86_64"]):
    config.unsupported = True
