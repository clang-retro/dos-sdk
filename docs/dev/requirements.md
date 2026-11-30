# What you need

- clang, `llvm-ar`, `llvm-ranlib` and `llvm-nm` built from
  [clang-retro/llvm](https://github.com/clang-retro/llvm) (branch `i8086`).
- An llvm-project source tree for compiler-rt (the same checkout).
- [clang-retro/picolibc](https://github.com/clang-retro/picolibc) (branch
  `i8086-msdos`).
- meson, ninja and cmake.
- A Watcom-style linker: OpenWatcom `wlink` or
  [JWlink](https://github.com/clang-retro/jwlink) (branch `i8086`). clang
  finds `wlink` or `jwlink` next to itself or on `PATH`, or takes
  `--ld-path=`.
- [emu2](https://github.com/dmsc/emu2) to run the tests, and Wine (with
  16-bit support, as in the 32-bit or WoW64 builds) for the Windows tests.

