#!/bin/sh
# Build a complete i8086-msdos sysroot: picolibc, compiler-rt builtins and
# libc++ for each memory model. See build-picolibc.sh, build-builtins.sh and
# build-libcxx.sh for the variables (LLVM_SRC, PICOLIBC_SRC, BIN, SYSROOT,
# MODELS). NO_CXX=1 skips libc++.
#
# Then the full-screen libraries (graphics, curses, cwin, tui, CXL and
# Turbo Vision) from clang-retro/consoleui: CONSOLEUI names its checkout
# (default: ../consoleui next to this one), TVISION_SRC is passed to it, and
# NO_CONSOLEUI=1 skips them. The 16-bit Windows libraries come last, from
# clang-retro/win16-sdk: WIN16_SDK names its checkout (default: ../win16-sdk
# next to this one), and NO_WIN16=1 skips them.
#
# The socket library (scripts/build-net.sh) needs the net/lwip submodule.
# The process kernel (kernel/build.sh) and the mouse driver
# (mouse/build.sh) go in $SYSROOT/bin.
#
# clang finds the sysroot with --sysroot=, or at <clang dir>/../i8086-msdos.
set -e
here=$(dirname "$0")
sh "$here/build-picolibc.sh"
sh "$here/build-builtins.sh"
[ -n "$NO_CXX" ] || sh "$here/build-libcxx.sh"
# The socket library (net/): lwIP over a packet driver. NO_NET=1 skips it.
[ -n "$NO_NET" ] || SYSROOT32= sh "$here/build-net.sh"
# The process kernel: KERNEL.COM and its images (docs/dos/kernel.md).
OUT=$SYSROOT/bin sh "$here/../kernel/build.sh"
# The mouse driver: MOUSE.COM (docs/mouse/index.md).
OUT=$SYSROOT/bin sh "$here/../mouse/build.sh"
if [ -z "$NO_CONSOLEUI" ]; then
  CONSOLEUI=${CONSOLEUI:-$here/../../consoleui}
  [ -f "$CONSOLEUI/build-sysroot.sh" ] || {
    echo "set CONSOLEUI to a clang-retro/consoleui checkout, or NO_CONSOLEUI=1" >&2
    exit 1
  }
  WORK=${WORK:-$PWD/build}/consoleui sh "$CONSOLEUI/build-sysroot.sh" "$SYSROOT"
fi
if [ -z "$NO_WIN16" ]; then
  WIN16_SDK=${WIN16_SDK:-$here/../../win16-sdk}
  [ -f "$WIN16_SDK/build-sysroot.sh" ] || {
    echo "set WIN16_SDK to a clang-retro/win16-sdk checkout, or NO_WIN16=1" >&2
    exit 1
  }
  DOS_SDK=$(cd "$here/.." && pwd) sh "$WIN16_SDK/build-sysroot.sh"
fi
