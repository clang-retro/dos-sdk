#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Run a bare 68000 kernel image in Unicorn and print the checksum and the
number of instructions that it ran.

    runbare68k.py IMAGE.bin   (loaded at 0x1000, started at 0x1000)
"""
import sys
from unicorn import Uc, UC_ARCH_M68K, UC_MODE_BIG_ENDIAN, UC_HOOK_CODE, UC_HOOK_INTR
from unicorn.m68k_const import UC_M68K_REG_D0, UC_CPU_M68K_M68000

def main():
    """Load the image, run it to the trap and print the result."""
    img = open(sys.argv[1], 'rb').read()
    uc = Uc(UC_ARCH_M68K, UC_MODE_BIG_ENDIAN)
    uc.ctl_set_cpu_model(UC_CPU_M68K_M68000)
    uc.mem_map(0, 0x100000)
    uc.mem_write(0x1000, img)
    n = [0]
    def code(uc, a, s, d):
        """Count one instruction."""
        n[0] += 1

    def intr(uc, no, d):
        """Stop at the trap that ends the kernel."""
        uc.emu_stop()
    uc.hook_add(UC_HOOK_CODE, code)
    uc.hook_add(UC_HOOK_INTR, intr)
    uc.emu_start(0x1000, 0xFFFFFFFF)
    print(uc.reg_read(UC_M68K_REG_D0) & 0xFFFFFFFF, n[0])

if __name__ == '__main__':
    main()
