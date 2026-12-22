# Speed and size sprint: data and analysis

This file has the data behind [the sprint plan](speed-size-sprint.md).
The toolchain is the nightly of 20 December 2026 (clang-retro/llvm
345a082). The raw results are in `bench/speed/results/`.

## How the data was made

- DOS sizes: `bench/size/run.sh` with `TUNED=1`, run in emu2. All
  programs gave the expected output.
- Speed: `bench/speed/run.sh`. The method is in [speed.md](speed.md).
  All targets printed the same checksum for each kernel.
- Other sizes: `bench/speed/size-multi.sh`.
- Hotspots: the linker maps (`bench/size/mapsyms.py` for DOS, lld
  `-Map` for the other targets) and the per-address profile of ntvcm
  (`-g`) for the Z80.

The counts below are the kernel count minus the count of the `null`
kernel. A ratio above 1.00 means that clang-retro is slower than the
reference.

## Speed results

### DOS, small model (8086), against Open Watcom 2

| Kernel | clang-retro bus bytes | Open Watcom bus bytes | Ratio |
|---|---|---|---|
| sieve | 1,042,390 | 817,141 | 1.28 |
| crc32 | 757,706 | 1,013,772 | 0.75 |
| long | 5,618,104 | 216,094 | **26.00** |
| mem | 1,125,084 | 127,554 | **8.82** |
| sort | 971,460 | 1,014,501 | 0.96 |
| matmul | 282,860 | 734,343 | 0.39 |
| float | 2,174,640 | 2,511,134 | 0.87 |
| printf | 673,661 | 184,249 | **3.66** |
| struct | 547,728 | 150,295 | **3.64** |

Clang-retro is faster on the loops that it compiles itself (`crc32`,
`matmul`, `float`). It is much slower where the work goes to the C
runtime: the 32-bit helpers (`long`, `printf`) and the memory functions
(`mem`, and the struct copy in `struct`).

### 6502, against cc65

| Kernel | clang-retro cycles | cc65 cycles | Ratio |
|---|---|---|---|
| sieve | 4,924,779 | 5,616,945 | 0.88 |
| crc32 | 1,628,752 | 14,759,237 | 0.11 |
| long | 6,850,490 | 9,088,764 | 0.75 |
| mem | 4,242,969 | 1,076,785 | **3.94** |
| sort | 6,350,193 | 21,206,826 | 0.30 |
| matmul | 7,146,616 | 21,074,267 | 0.34 |
| float | 3,527,683 | (cc65 has no float) | - |
| printf | 1,130,395 | 896,379 | 1.26 |
| struct | 1,476,848 | 2,266,148 | 0.65 |

The compiled code is good. The memory functions and `printf` are slower
than the assembly of cc65.

### Bare 68000, against GCC 13

Both compilers build the same C and use the same compiler-rt helpers.

| Kernel | clang-retro instructions | GCC instructions | Ratio | clang-retro bytes | GCC bytes |
|---|---|---|---|---|---|
| sieve | 332,735 | 337,789 | 0.99 | 170 | 102 |
| crc32 | 156,206 | 180,770 | 0.86 | 188 | 106 |
| long | 1,233,612 | 1,233,617 | 1.00 | 164 | 124 |
| mem | 571,344 | 341,743 | **1.67** | 260 | 196 |
| sort | 384,270 | 375,325 | 1.02 | 284 | 144 |
| matmul | 98,137 | 64,043 | **1.53** | 384 | 238 |
| float | 544,415 | 549,579 | 0.99 | 210 | 182 |
| struct | 294,350 | 184,075 | **1.60** | 355 | 257 |
| `bare.c` (6 library functions) | - | - | - | 480 | 208 |

The code from clang-retro is 1.2 to 2.3 times larger. Example: the
`memcpy` loop of clang-retro has 9 instructions. It uses
`add.l #1` (6 bytes) where `addq.l #1` (2 bytes) is correct, and it
copies addresses through data registers. GCC uses 5 instructions with
an index register.

In the CD-i C library (430 KB of code), a count of the instructions
shows these patterns:

| Pattern | Count | Better form | Bytes saved each |
|---|---|---|---|
| `add.l #1..8` / `sub.l #1..8` | 2,246 | `addq` / `subq` | 4 |
| `adda.l #1..8` / `suba.l #1..8` | 310 | `addq` / `subq` | 4 |
| `cmpi.x #0` | 4,153 | `tst.x` | 2 to 4 |
| `suba.l #n,%sp` then `movem.l` to `(0,%sp)` | 673 | `movem.l` with `-(%sp)` | 4 to 6 |

These four patterns alone are about 25 KB, which is 6% of the code. The
use of `(An)+` and `DBRA` in loops gives more.

### Z80 and 8080 (CP/M-80)

There is no reference compiler in the benchmark. Compare with the 6502,
which has a similar class of processor.

| Kernel | Z80 cycles | 8080 cycles | 6502 cycles |
|---|---|---|---|
| sieve | 10,217,909 | 11,330,235 | 4,924,779 |
| crc32 | 13,675,512 | 20,546,413 | 1,628,752 |
| long | 99,754,820 | 133,578,542 | 6,850,490 |
| mem | 12,809,006 | 14,109,692 | 4,242,969 |
| sort | 22,090,843 | 26,899,082 | 6,350,193 |
| matmul | 98,128,402 | 140,891,302 | 7,146,616 |
| float | **568,012,386** | **823,068,888** | 3,527,683 |
| printf | 11,600,161 | 15,358,501 | 1,130,395 |
| struct | 6,511,650 | 7,071,570 | 1,476,848 |

The `float` kernel takes 142 seconds on a 4 MHz Z80. The profile shows
where the time goes:

| Kernel | Hottest functions (share of all instructions) |
|---|---|
| float | `__mulsi3` 95.2%, `__muldi3` 1.4%, `__addsf3` 1.4% |
| matmul | `__mulsi3` 93.2% |
| long | `__udivsi3` 47.0%, `__umodsi3` 38.6%, `__mulsi3` 8.0% |

`compiler-rt/lib/builtins/z80/mulsi3.c` is a C loop. Each 32-bit shift
in the loop is a call to `__ashlsi3` or `__lshrsi3`. The 32-bit
division is the generic C code.

### CD-i (68000)

| Kernel | Instructions |
|---|---|
| sieve | 324,774 |
| crc32 | 168,651 |
| long | 1,245,126 |
| mem | 439,612 |
| sort | 389,702 |
| matmul | 111,820 |
| float | 548,978 |
| printf | 318,935 |
| struct | 181,019 |

The `long` kernel uses the generic C division of compiler-rt. The 68000
has `DIVU` (32 by 16 bits), which a fast path can use when the divisor
is less than 65536.

## Size results

### DOS, against the earlier results

The earlier results are the `clang` rows of the project's
`bench-size/results.csv`. Sizes are .COM or .EXE file sizes in bytes.

| Program | Model | Earlier | Now | Change |
|---|---|---|---|---|
| hello_c | tiny | 4,208 | 4,594 | +386 |
| hello_c | large | 6,048 | 9,724 | **+3,676** |
| hello_iostream | tiny | 11,500 | 12,640 | +1,140 |
| strvec | tiny | 15,312 | 16,456 | +1,144 |
| virtual | tiny | 8,124 | 9,388 | +1,264 |
| except | tiny | 19,396 | 20,460 | +1,064 |

BSS grew too: `virtual` in the small model went from 866 to 1,998
bytes.

### Causes of the DOS growth

| Cause | Programs | Cost | How found |
|---|---|---|---|
| In the far-data models, `printf("...\n")` becomes `__i_printf`, not `puts`. | all large, compact and huge programs | 3.7 KB code | `-S` output: the small model calls `_puts` |
| `abort` links `kill` and the signal code (`sigcore.c`), with an 898-byte `__msdos_sig_timer` table. | all C++ programs | 339 B code, 931 B BSS | map of `virtual` |
| `__msdos_error` is 884 bytes in iostream programs, 196 in C programs. | iostream, strvec | about 690 B | maps |
| `__bufio_seek` (584 B) is in programs that only write. | all stdio programs | up to 584 B | maps |

### DOS hotspots that are not regressions

| Hotspot | Size | Where |
|---|---|---|
| `__ashlsi3` (C) | 748 B | `virtual` |
| `__udivsi3` (C) | 673 B | all programs with `printf` of a number |
| `__i_vfprintf` | 2,118 B | `virtual`, `strvec`, `except` |
| libc++abi `private_typeinfo.cpp` | 4,215 B | `except` |
| libc++abi `cxa_personality.cpp` | 1,827 B | `except` |
| libc++abi `fallback_malloc.cpp` | 481 B | `except` |
| libc++ `verbose_abort` | 310 B, and it links `vfprintf` | iostream, strvec |
| `std::__introsort` for two types | 1.5 KB | `strvec` |

The `TUNED=1` build (quiet abort and integer `printf`) measured these
savings: `hello_iostream` tiny -374 B, `strvec` tiny -524 B. In `except`,
`vfprintf` comes from the abort message of libc++abi, so the libc++
change alone does not remove it.

### Other targets

File sizes in bytes. "-" means that the program did not build (no C++
library for that target in the nightly).

| Target | hello_c | hello_iostream | strvec | virtual | except |
|---|---|---|---|---|---|
| DOS small | 4,744 | 12,790 | 16,604 | 9,538 | 20,604 |
| CP/M-86 small | 8,912 | - | - | - | - |
| Z80 CP/M | 7,600 | - | - | - | - |
| Commodore 64 | 201 | - | - | 7,939 | - |
| Amiga | 12,088 | - | - | - | - |
| Atari ST | 6,304 | - | - | - | - |
| CD-i | 5,022 | **168,504** | 39,744 | 20,034 | 78,766 |
| Mac 68k (MacBinary) | 37,632 | **433,920** | 111,360 | 50,432 | 99,200 |

More programs (DOS small and large, and CD-i):

| Program | DOS small | DOS large | CD-i |
|---|---|---|---|
| `printf` of integers | 7,670 | 9,742 | **18,862** |
| `printf` of a double | 19,044 | 22,230 | 18,840 |
| `std::vector` with `printf` | 9,950 | 12,864 | 19,870 |
| `std::format` of an integer | code 29 KB too large for 64 KB | link error | link error |

Analysis:

- **CD-i iostream.** `libc++.a(locale.cpp)` is 129 KB of the program.
  The program also links `vfscanf`, `strftime` and the Ryu tables. The
  DOS build of libc++ does not link these.
- **CD-i `printf`.** A program that prints one integer links the full
  `vfprintf` with float support (18.9 KB). DOS uses `__i_vfprintf` for
  the same program.
- **Amiga.** `files.c`, `stat.c` and `fd.c` of the AmigaOS layer come
  in with `stdout`. The Atari ST hello is half the size.
- **`std::format`.** In the DOS large model the link fails:
  `std::__append_n_digits` and `std::__append_nine_digits` are not in
  libc++.a. On the CD-i the data is larger than the 64 KB that the
  16-bit `A6` offsets can reach.
- **Missing C++ libraries.** The nightly has no libc++ for the Amiga,
  the Atari ST, CP/M and the 6502. That is a gap in features, not in
  size. It is not in this sprint.

## Notes on each plan item

### Item 1: CI gate

Run `bench/size/run.sh` (DOS tiny, small and large) and
`bench/speed/run.sh` (DOS, Z80 and CD-i) in the toolchain workflow.
Compare with the CSV files in `bench/speed/results/`. Fail when a size
grows by more than 2% or when a checksum changes. Run the job only when
the runtime, libc, libc++ or the backend of a size-limited target
changes. A push to main runs all of it.

### Item 2: regressions

- Make the `printf` to `puts` change work when the string is in a far
  segment. Examine the address-space checks in `SimplifyLibCalls.cpp`.
  Also examine the order of the `puts` change and the integer-`printf`
  change.
- Make `abort` call `_exit(3)` after it writes its message. Link the
  signal code only when the program calls `signal` or `raise`.
- Find what pulls the large `__msdos_error` and `__bufio_seek` into
  programs that do not need them.

### Item 4: 8086 helpers

The 8086 `DIV` divides 32 bits by 16 bits. For a 32-bit divisor that is
less than 65536, two `DIV` instructions give the quotient. For a larger
divisor, a short normalize-and-correct loop is enough. Put `__udivsi3`
and `__umodsi3` in one routine that returns both, as `udivmod`. Put each
model's version (near and far return) in its own object. Do the same for
`__mulsi3` (three `MUL` instructions) and the 32-bit shifts.

### Item 5: 8086 string functions

`memcpy` and `memset` move words with `REP MOVSW` and `REP STOSW`, and
then one odd byte. `strlen` uses `REPNE SCASB`. Each memory model needs
its own pointer forms (near, far and huge).

### Item 6: Z80 and 8080 helpers

Replace `z80/mulsi3.c` with an assembly shift-and-add loop that keeps the
32-bit values in registers and on the stack, with no calls. Add
`__mulhisi3` (16 by 16 to 32), and have the backend use it for
`(long)a * (long)b` when both values are 16 bits. Write `__udivmodsi4` in
assembly. The soft-float multiply then becomes fast too, because 95% of
its time is in `__mulsi3`.

### Item 7: 68000 division

Use `DIVU.W` when the high half of the divisor is zero and the quotient
fits. Otherwise use a shift-and-subtract loop. The 68020 and later can
use `DIVU.L`; select it with `-mcpu`.

### Item 9: lean libc++ on the CD-i

Use the same libc++ configuration as the DOS sysroot for the facets and
the locale. Check that `hello_iostream`, `strvec` and `except` give the
same output in os9run before and after.

### Item 10: 68000 code

Add patterns or peepholes for: `ADDQ`/`SUBQ` for 1 to 8, `TST` for a
compare with 0, `MOVEQ` for -128 to 127, `(An)+` and `-(An)` addressing
in loops, `DBRA` for counted loops, and `LINK`/`MOVEM` with `-(SP)` in
the prologue. Measure each one on the CD-i libc size and the bare
benchmark.
