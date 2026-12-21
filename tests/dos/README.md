# DOS console and memory tests

`conio.c` tests `<conio.h>` and the Turbo C parts of `<dos.h>`: text
windows and wrapping, colors, scrolling, `gettext`, `puttext` and
`movetext`, `ungetch`, `int86`, `intdos` and `intdosx` with the carry
flag, `segread`, `peekb` and `delay`. `tests/run-tests.sh` runs it in emu2
for every model. emu2 shows video memory only on a terminal, so the
script runs it under `script(1)`.

`memext.c` tests `<xms.h>` and `<ems.h>`: it allocates, copies, locks,
resizes and frees XMS blocks, and maps and reads EMS pages. emu2 has no
XMS driver and no EMS manager, so the smoke test of clang-retro/toolchain (`packaging/smoke-test.sh`) runs it in
DOSBox, in the 16-bit models and as a 32-bit program. The 32-bit program
needs an extended memory limit for DOS/32A (`tools/dos32a-extmem.py`).

The tests and examples of the graphics and text-mode libraries are in
[clang-retro/consoleui](https://github.com/clang-retro/consoleui).
