#!/usr/bin/env python3
# Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
# See https://llvm.org/LICENSE.txt for license information.
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Compare selected upstream glibc tests using their own Make test rules."""

import argparse
import collections
import json
from pathlib import Path
import shlex
import subprocess
import tempfile


def run(command, log):
    with log.open("w") as output:
        return subprocess.run(
            command, stdout=output, stderr=subprocess.STDOUT
        ).returncode


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for option in (
        "source",
        "plain",
        "build",
        "compiler",
        "config-prefix",
        "make",
        "readelf",
        "output",
    ):
        parser.add_argument("--" + option, required=True, type=Path)
    parser.add_argument("tests", nargs="+", help="upstream subdir/test names")
    args = parser.parse_args()
    groups = collections.defaultdict(list)
    for test in args.tests:
        path = Path(test)
        if len(path.parts) != 2 or any(part in (".", "..") for part in path.parts):
            parser.error("tests must have the form subdir/test")
        groups[path.parent.name].append(path.name)
    args.output.mkdir(parents=True, exist_ok=True)
    args.output = Path(tempfile.mkdtemp(prefix="run-", dir=args.output))
    print("Results:", args.output, flush=True)
    rows = {}
    for subdir, tests in groups.items():
        sections = []
        for mode, build in (("plain", args.plain), ("ptsan", args.build)):
            dest = args.output / subdir / mode
            (dest / "support").mkdir(parents=True)
            (dest / subdir).mkdir()
            common = [
                str(args.make),
                "-r",
                "--output-sync=target",
                "-k",
                f"objdir={build}",
                f"CC={args.compiler}",
                f"libsupport={dest}/support/libsupport_nonshared.a",
                f"libm={build}/math/libm.a",
                "test-wrapper=timeout 300",
                "gen-locales=",
                f"run-program-env=GCONV_PATH={args.plain}/iconvdata LOCPATH={args.plain}/localedata LC_ALL=C",
                "host-test-program-cmd=$(built-program-file) 2>$(@:.out=.err)",
                "test-name=$(subdir)/$(test-xfail-name)",
                "evaluate-test=$(..)scripts/evaluate-test.sh $(test-name) $$? $(if $(test-xfail-$(test-xfail-name)),true,false) false > $(@:.out=.test-result)",
                "LDFLAGS=-Wl,-Map=$@.map",
            ]
            if mode == "ptsan":
                compiler = shlex.quote(str(args.compiler))
                prefix = shlex.quote(str(args.config_prefix))
                common += [
                    "config-extra-cflags=$(if $(filter libsupport testsuite testsuite_internal,$(in-module)),$(ptsan-flags) -mllvm -ptsan-abort-on-error) $(if $(filter $(ptsan-section-tests),$(@F)),-mllvm -ptsan-global-section=impls)",
                    "ptsan-section-tests=" + " ".join(sections),
                    "config-extra-cppflags=",
                    f"+link-static-tests={compiler} --config={prefix}-c-link.cfg -o $@ $(LDFLAGS) $(LDFLAGS-$(@F)) $(filter-out $(csu-objpfx)% $(common-objpfx)libc.a,$(filter %.o %.oS %.a,$^)) $(LDLIBS-$(@F)) @{prefix}-c-libs.rsp",
                ]
            support_status = run(
                common
                + [
                    "-C",
                    str(args.source / "support"),
                    f"objpfx={dest}/support/",
                    f"{dest}/support/libsupport_nonshared.a",
                ],
                dest / "support.log",
            )
            if support_status == 0:
                run(
                    common
                    + [
                        "-C",
                        str(args.source / subdir),
                        f"objpfx={dest}/{subdir}/",
                        "tests=" + " ".join(tests),
                        "tests-static=" + " ".join(tests),
                        *[f"{dest}/{subdir}/{test}.out" for test in tests],
                    ],
                    dest / "tests.log",
                )
            for test in tests:
                result = dest / subdir / (test + ".test-result")
                rows.setdefault(subdir + "/" + test, {})[mode] = (
                    result.read_text().split(":")[0] if result.exists() else "ERROR"
                )
                if mode == "plain":
                    # Instrument only tests that actually own an implementation
                    # table, not every source including test-string.h.
                    obj = dest / subdir / (test + ".o")
                    if obj.exists():
                        elf = subprocess.run(
                            [args.readelf, "-SW", obj], text=True, capture_output=True
                        )
                        if elf.returncode:
                            raise RuntimeError(f"readelf failed: {obj}: {elf.stderr}")
                        if " impls " in elf.stdout:
                            sections.append(test + ".o")
    (args.output / "summary.json").write_text(json.dumps(rows, indent=2) + "\n")
    for test, row in rows.items():
        print(test, row)
    return int(
        any(
            row["ptsan"] in ("FAIL", "XPASS") or "ERROR" in row.values()
            for row in rows.values()
        )
    )


if __name__ == "__main__":
    raise SystemExit(main())
