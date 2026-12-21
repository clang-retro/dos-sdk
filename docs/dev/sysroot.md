# Building a sysroot

```sh
LLVM_SRC=~/llvm-project PICOLIBC_SRC=~/picolibc BIN=~/llvm-build/bin \
WIN16_SDK=~/win16-sdk SYSROOT=$PWD/sysroot sh scripts/build-sysroot.sh
```

`MODELS="small"` builds one model only. `WORK=` sets the build directory
(default `./build`). `NO_CXX=1` skips libc++. The parts run on their own,
in this order, as `scripts/build-picolibc.sh`, `scripts/build-builtins.sh`,
`scripts/build-libcxx.sh`, consoleui's `build-sysroot.sh` (`libgraph.a`,
`libcurses.a`, `libcwin.a`, `libtui.a`, `libcxl.a` and Turbo Vision) and
win16-sdk's `build-sysroot.sh` (the 16-bit Windows libraries, which runs
the builtins and libc++ scripts here again with `OS=win16`, as Windows returns
structures through far pointers in every model; `WIN16_MODELS=` picks its
models). `WIN16_SDK=` names the win16-sdk checkout (default `../win16-sdk`
next to this one), and `NO_WIN16=1` skips the Windows libraries.
The libc++ script also builds for 16-bit OS/2 (`OS=os2`, into
`lib/os2/<model>`, which os2-sdk's `build-sysroot.sh 16` uses) and for
CP/M-86 (`OS=cpm`, into a cpm-sdk sysroot). The DOS and 16-bit OS/2
libraries have threads; the Windows and CP/M-86 libraries do not.
`<__config_site>` turns the threads on when `__MSDOS__` or `__OS2__` is
defined.
`CONSOLEUI=` names the clang-retro/consoleui checkout (default
`../consoleui` next to this one), and `NO_CONSOLEUI=1` skips its
libraries. consoleui gets magiblot/tvision for Turbo Vision when
`TVISION_SRC=` is not set.

