#!/usr/bin/python3
"""Keep Bazel's host tools native; apply a generated config to target actions."""
import json
import os
from pathlib import Path
import shlex
import sys

from ptsan_ci_modes import CONFIGURATIONS

TARGET = '-DPTSAN_FLEETBENCH_TARGET'


def command(config, arguments):
    args = []
    for arg in arguments:
        if arg.startswith('@'):
            args.extend(shlex.split(Path(arg[1:]).read_text()))
        else:
            args.append(arg)
    compiler = config['build'] + '/bin/clang'
    extra = ['--no-default-config']
    if TARGET in args:
        args.remove(TARGET)
        extra += config['flags']
        if config['mode'] != 'plain-glibc':
            args = [arg for arg in args if arg != '-lstdc++']
        if not any(arg in args for arg in ('-c', '-E', '-S', '-fsyntax-only')):
            compiler += '++'
            # Abseil's stack walker needs the unwinder even with exceptions off.
            extra += ['-Wl,-u,_Unwind_GetIPInfo', '-lpthread', '-ldl', '-lrt']
            mode = CONFIGURATIONS[config['mode']]
            if mode.instrumented_glibc:
                # The generated glibc configuration keeps compile and link
                # phases separate; only application actions reach this branch.
                validate = '-fsanitize-ptsan-runtime-validate' in config['flags']
                prefix = config['build'] + '/bin/' + mode.glibc_config
                extra = ['--no-default-config', '--config=' + prefix + '-cxx-link.cfg']
                args = [arg for arg in args if arg not in
                        ('-static', '-static-libstdc++', '-static-libgcc', '-pie')]
                suffix = '-validate' if validate else ''
                args += ['@' + prefix + '-cxx' + suffix + '-libs.rsp']
    return [compiler, *extra, *args]


if __name__ == '__main__':
    config = json.loads(Path(sys.argv[1]).read_text())
    argv = command(config, sys.argv[2:])
    os.execv(argv[0], argv)
