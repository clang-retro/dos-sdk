# Speed and size sprint plan

This plan is for the sprint of 28 December 2026. The sprint makes code
faster and smaller on the size-limited targets: 16-bit DOS, Windows 3.x,
OS/2 1.x and CP/M-86 (the 8086), CP/M-80 (the Z80 and the 8080), the
6502, and the 68000 (Amiga, Atari ST, CD-i and classic Mac OS).

The measurements are from the nightly toolchain of 20 December 2026
(clang-retro/llvm 345a082). The data, the method and the analysis of
each item are in [speed-size-sprint-details.md](speed-size-sprint-details.md).
The benchmarks are in `bench/size` and `bench/speed`.

## Main findings

1. **The 32-bit runtime helpers are slow on the 8086, the Z80 and the
   8080.** They are generic C. On DOS, 32-bit division is 26 times
   slower than Open Watcom. On the Z80, `__mulsi3` uses 95% of the time
   of the float kernel.
2. **The DOS C library has no assembly for `memcpy`, `memset` and the
   string functions.** The `mem` kernel moves 8.8 times more bytes on the
   bus than Open Watcom, and the `struct` kernel 3.6 times more.
3. **Programs became larger since the earlier size results.** A
   large-model `printf("Hello\n")` no longer becomes `puts` (+3.7 KB).
   `abort` now links the signal code (+340 B code, +930 B BSS).
4. **The 68000 code from clang is 30% to 130% larger than the code from
   GCC.** Clang does not use `ADDQ`, `SUBQ`, `TST`, `MOVEQ` and `(An)+`
   where it can.
5. **The 68000 targets link too much library code.** A CD-i program
   that prints an integer is 18.8 KB (5 KB with `puts`). A CD-i iostream
   hello is 168 KB, against 12.6 KB on DOS, because `locale.cpp` is
   linked in full.
6. **`std::format` does not fit the 16-bit targets.** In the small model
   its code is 29 KB too large for one segment. In the large model and on
   the CD-i it does not link.

## Plan

The order puts quick fixes and large wins first. "Days" is the work of
one person. The wins are estimates, except where the details file says
"measured".

| # | Work | Targets | Estimated win | Days |
|---|---|---|---|---|
| 1 | Add a size and speed gate to CI, with the results of this plan as the baseline. | all | Stops new regressions. | 0.5 |
| 2 | Fix the regressions: `puts` in far-data models, `abort` without signals, the `__msdos_error` growth, `bufio_seek` in write-only programs. | DOS, Win16, OS/2, CP/M-86 | -3.7 KB large hello; -1.3 KB BSS and -0.3 to -1 KB code per C++ program | 1 |
| 3 | Make the quiet abort message the default in libc++ and libc++abi. | 8086, 68000 | -0.4 to -2 KB per C++ program (partly measured) | 0.5 |
| 4 | Write 32-bit multiply, divide and shift helpers in assembly for the 8086. Use `DIV` and `MUL`. | 8086 | `long` 15 to 25 times faster; -1.2 KB per program that uses them | 1 |
| 5 | Write `memcpy`, `memset`, `memmove`, `strlen`, `strcmp` and `strcpy` in assembly for the 8086. Use `REP MOVSW` and `REP STOSW`. | 8086 | `mem` about 8 times faster; `struct` about 2.5 times faster | 1 |
| 6 | Write 32-bit multiply, divide and shift helpers in assembly for the Z80 and the 8080. Add a 16x16 to 32 multiply. | Z80, 8080 | `float`, `matmul` and `long` 5 to 10 times faster | 1.5 |
| 7 | Write `__udivsi3`, `__umodsi3`, `__divsi3` and `__modsi3` for the 68000 with a `DIVU` fast path. | 68000 | `long` 4 to 6 times faster | 0.5 |
| 8 | Use the integer-only `printf` on the 68000 targets, as on DOS. | Amiga, Atari, CD-i, Mac | -12 KB per program that prints integers | 0.5 |
| 9 | Build a lean libc++ for the CD-i, as on DOS (no full `locale.cpp`). | CD-i | iostream hello 168 KB to about 25 KB | 1.5 |
| 10 | Add 68000 peephole and selection fixes: `ADDQ`/`SUBQ`, `TST`, `MOVEQ`, `(An)+`, `DBRA`. | 68000 | -6% or more code; `mem` and `struct` 1.5 times faster | 3 |
| 11 | Fix the `std::format` link errors, then make a lean `std::format` that links float code only when it is used. | 8086, 68000 | `std::format` fits the small model (target: less than 20 KB) | 2 |
| 12 | Improve the 8086 register choice for indexed addresses (`BX`, `SI`, `DI`). | 8086 | `sieve` 1.28 times Watcom to about 1.0; -5% code | 3 |
| 13 | Make the classic Mac 68k console and libstdc++ iostream smaller. | Mac 68k | hello 37.6 KB, iostream 434 KB: large wins, to measure | 2 |
| 14 | Remove the file and stat code from the Amiga start code for `stdout`. | Amiga | hello 12.1 KB to about 7 KB | 0.5 |
| 15 | Write the 6502 memory functions in assembly and make `printf` smaller. | 6502 | `mem` 3.9 times cc65 to about 1; -1 to -2 KB | 1 |

## Sprint schedule

A one-week sprint can do items 1 to 9. Item 10 is a stretch goal. Items
11 to 15 go to the next sprint.

| Day | Items | Result at the end of the day |
|---|---|---|
| 1 | 1, 2, 3 | CI gate on; DOS sizes at or below the earlier results |
| 2 | 4, 5 | 8086 runtime and string functions in assembly |
| 3 | 6, 7 | Z80, 8080 and 68000 runtime helpers in assembly |
| 4 | 8, 9 | Integer `printf` on the 68000; lean libc++ on the CD-i |
| 5 | 10 (start), measure | First 68000 peepholes; new results in `bench/speed/results` |

## Rules for the sprint

- Measure each change with `bench/size/run.sh` and `bench/speed/run.sh`.
  Record the result in the pull request.
- Keep each checksum the same. A change that alters a checksum is a bug.
- Write the new assembly from the processor manuals. Do not copy code
  from libraries that we cannot redistribute.
- Put each helper in its own object file, so that the linker takes only
  the helpers that a program uses.
