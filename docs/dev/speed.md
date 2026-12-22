# Speed benchmark

`bench/speed/run.sh` measures how fast the code from clang-retro is on
the size-limited targets. It builds each kernel in
`bench/speed/src/kernels.c` as one program, runs the program in an
emulator, and writes the work that the emulator counted to
`out/speed.csv`.

## Kernels

Each kernel is a loop that old programs often have. Each kernel returns a
checksum. The program prints the checksum, so the compiler cannot remove
the work. All targets must print the same checksum.

| Kernel | Work |
|---|---|
| `null` | No work. Subtract its count from the other counts. |
| `sieve` | Sieve of Eratosthenes on 4096 bytes. Byte arrays and loops. |
| `crc32` | Bitwise CRC-32 of 512 bytes. 32-bit shifts and XOR. |
| `long` | 32-bit multiplication, division and remainder. |
| `mem` | `memset`, `memcpy`, `memmove`, `strlen` and `strcmp` on 1 KiB. |
| `sort` | Insertion sort of 200 16-bit values. |
| `matmul` | 12x12 matrix product, 16-bit values, 32-bit sums. |
| `float` | Single-precision add, multiply, divide and conversion. |
| `printf` | `sprintf` with `%d %u %ld %s %x`. |
| `struct` | Linked-list walk, struct copy and calls through pointers. |

The source is C89, so that cc65 and Open Watcom can build it.

## Targets and units

| Target | Emulator | Unit | Reference |
|---|---|---|---|
| DOS, small model (8086) | emu2 with `tools/emu2-icount.patch` | bytes on the bus (code fetch and data), and instructions | Open Watcom 2 (`-os -s -0`) |
| 6502 (llvm-mos `sim`) | `mos-sim --cycles` | cycles | cc65 (`-Oirs`, `sim6502`) |
| CP/M-80, Z80 and 8080 | `ntvcm -p` | cycles | none |
| CD-i (68000, OS-9) | `tools/os9count.py` (os9run with a counter) | instructions | none |
| Bare 68000 | `tools/runbare68k.py` (Unicorn) | instructions | GCC 13 (`-Os -mcpu=68000`) |

On the 8086 the bus is the limit, so bus bytes are a better measure than
instructions. `REP MOVSW` is one instruction, but it moves many bytes.

The bare 68000 run compiles `kernels.c` with `-DBARE` and `bare.c` with
both compilers, and links both with the same compiler-rt builtins. It
compares the code that each compiler makes, not the C libraries.

## Tools that you need

- emu2: build it from source with `tools/emu2-icount.patch`. Set
  `EMU2_ICOUNT=FILE` and emu2 writes the instruction count and the bus
  byte count to `FILE` at exit.
- Unicorn for Python (`pip install unicorn`), for the 68000 runs.
- The MOS SDK (`mos-sdk/build-sdk.sh`) and the CP/M-80 sysroots
  (`cpm-sdk/build-sysroot-80.sh`), installed in the toolchain.
- Optional references: Open Watcom 2, cc65 and an m68k GCC. The
  benchmark uses them only to compare. Do not ship them.

## Size on other targets

`bench/speed/size-multi.sh` builds the programs of `bench/size` for
CP/M-86, CP/M-80 (Z80), the Commodore 64, the Amiga, the Atari ST, the
CD-i and the classic Mac OS (68k), and writes the file sizes to
`out/size-multi.csv`.
