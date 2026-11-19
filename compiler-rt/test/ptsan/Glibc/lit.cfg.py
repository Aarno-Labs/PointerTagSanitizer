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

compiler = shlex.quote(config.glibc_compiler)
config.substitutions.append(("%glibc_clang", compiler))
prefix = config.glibc_config
flags = " -O2 -g -mllvm -ptsan-abort-on-error -I" + shlex.quote(
    os.path.join(config.test_source_root, "..", "Inputs")
)
if mode.startswith("id32-"):
    flags += " -DPTSAN_TEST_32_BIT_IDS"
for name, suffix in (("%glibc_cc", "-c"), ("%glibc_cxx", "")):
    config.substitutions.append(
        (
            name,
            compiler
            + " --config="
            + shlex.quote(prefix + suffix + ".cfg")
            + flags
            + " -c",
        )
    )
config.substitutions.append(
    ("%glibc_validate_libs", "@" + shlex.quote(prefix + "-c-validate-libs.rsp"))
)
for name, language in (("%glibc", "c"), ("%glibcxx", "cxx")):
    config.substitutions.append(
        (
            name + "_link",
            compiler
            + " --config="
            + shlex.quote(prefix + "-" + language + "-link.cfg"),
        )
    )
    config.substitutions.append(
        (name + "_libs", "@" + shlex.quote(prefix + "-" + language + "-libs.rsp"))
    )
config.substitutions.append(
    (
        "%glibc_native",
        compiler
        + " --config="
        + shlex.quote(os.path.join(os.path.dirname(prefix), "ptsan-glibc-plain.cfg")),
    )
)
if config.host_os != "Linux" or config.host_arch != "x86_64":
    config.unsupported = True
