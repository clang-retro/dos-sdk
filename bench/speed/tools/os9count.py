#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Run an OS-9/68K program module in os9run and count its instructions.

    OS9RUN=path/to/os9run.py OS9_ICOUNT=FILE os9count.py MODULE [PARAMETERS...]

os9count uses os9run.py from the toolchain (share/clang-retro). It adds a
hook that counts each instruction that the 68000 runs, and at exit it
writes the count to FILE. The exit status is the status of the program.
"""
import importlib.util
import os
import sys

from unicorn import UC_HOOK_CODE


def load_os9run():
    """Load os9run.py from $OS9RUN and return the module."""
    path = os.environ.get('OS9RUN')
    if not path:
        sys.exit('os9count: set OS9RUN to the path of os9run.py')
    spec = importlib.util.spec_from_file_location('os9run', path)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


os9run = load_os9run()


class CountingOS9(os9run.OS9):
    """An os9run process that counts the instructions that it runs."""

    # The processes that were made, to read their counts at exit.
    made = []

    def __init__(self, *args, **kwargs):
        """Make the process and add the counting hook."""
        super().__init__(*args, **kwargs)
        self.icount = 0
        self.uc.hook_add(UC_HOOK_CODE, self.on_count)
        CountingOS9.made.append(self)

    def on_count(self, uc, addr, size, data):
        """Count one instruction."""
        self.icount += 1


def main():
    """Run the module and write the instruction count."""
    os9run.OS9 = CountingOS9
    try:
        return os9run.main()
    finally:
        out = os.environ.get('OS9_ICOUNT')
        if out and CountingOS9.made:
            with open(out, 'w') as f:
                f.write('%d\n' % CountingOS9.made[0].icount)


if __name__ == '__main__':
    sys.exit(main())
