# Classic Mac OS

The classic Mac OS tools that were here (the 68k and PowerPC linkers
`codelink.py`, `peflink.py` and `fatlink.py`, `start.s`, the import
index, `sim68k.py` and the MAME and QEMU harnesses) moved to
[clang-retro/mac-sdk](https://github.com/clang-retro/mac-sdk), next to
the Toolbox headers and the runtime library:

- `tools/link/` has the linkers, `tools/macapp.py` compiles and links
  an application in one step, and `tools/sim68k.py`, `tools/mame/` and
  `tools/qemu/` are the emulator harnesses.
- See its README's "Building applications" section, also at
  <https://clang-retro.github.io/mac-sdk/building/>.

## The sysroot

The toolchain release has a ready-made classic Mac OS sysroot,
`macos-classic`, for 68k and PowerPC (System 6 to Mac OS 9). It holds
mac-sdk's Toolbox headers, picolibc and the Mac layer, the builtins,
libstdc++ and libunwind, `macapp.py` and the linkers. No file from Apple
is in it. Get it with:

```sh
packaging/get-toolchain.sh -s macos-classic ~/retro
CLANG=path/to/clang python3 ~/retro/macos-classic/tools/macapp.py -o Hello.bin hello.c
```

`packaging/build-sysroot.sh macos-classic OUT` of
[clang-retro/toolchain](https://github.com/clang-retro/toolchain) builds it with mac-sdk's
`build-sysroot.sh` (set `MAC_SDK`, `PICOLIBC_SRC` and, for C++,
`GCC_SRC`). See mac-sdk's `docs/sysroot.md`.
