# -*- Python -*-

import os
import shlex

config.name = "PointerTagSanitizerGlibc-" + config.glibc_mode
config.test_source_root = os.path.dirname(__file__)
config.suffixes = [".c", ".cpp", ".test"]
config.excludes.add("Inputs")
config.available_features.add("glibc-instrumented")
mode = config.glibc_mode
if mode == "plain":
    config.available_features.discard("glibc-instrumented")
    config.available_features.add("glibc-baseline")
else:
    config.available_features.add(
        "glibc-shared" if mode.endswith("-shared") else "glibc-static"
    )
    if "nonstrict" not in mode:
        config.available_features.add("glibc-strict")
    if mode.startswith("id32-"):
        config.available_features.add("glibc-id32")
    if "-lam" in mode:
        config.available_features.add("glibc-lam")

compiler = shlex.quote(config.glibc_compiler)
config.substitutions.append(("%glibc_clang", compiler))
prefix = config.glibc_config
libc = os.path.realpath(
    os.path.join(
        os.path.dirname(prefix),
        "..",
        "ptsan",
        "glibc-" + mode,
        "libc",
        "lib",
        "libc.so.6",
    )
)
config.substitutions.append(("%glibc_libc", shlex.quote(libc)))
flags = " -O2 -g -mllvm -ptsan-abort-on-error -I" + shlex.quote(
    os.path.join(config.test_source_root, "..", "Inputs")
)
if mode.startswith("id32-"):
    flags += " -DPTSAN_TEST_32_BIT_IDS"
for name, driver, suffix in (("%glibc_cc", "", "-c"), ("%glibc_cxx", " --driver-mode=g++", "")):
    config.substitutions.append(
        (name, compiler + driver + " --config=" + shlex.quote(prefix + suffix + ".cfg") + flags)
    )
config.substitutions.append(
    (
        "%glibc_native",
        compiler
        + " --config="
        + shlex.quote(os.path.join(os.path.dirname(prefix), "ptsan-glibc-plain.cfg")),
    )
)
if config.target_os != "Linux" or config.host_arch != "x86_64":
    config.unsupported = True
