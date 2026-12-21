#!/bin/sh
# Build and install the clang-retro LLVM tools for one host.
#
#   packaging/build-llvm.sh HOST
#
#   HOST      linux (x86_64) or windows (x86_64, cross-compiled on Linux
#             for mingw-w64, with the mingw-w64 GCC's libraries, posix
#             threads). Both are built with clang and lld.
#   LLVM_SRC  clang-retro/llvm checkout
#   PREFIX    install directory
#   WORK      build directory (default: ./build-llvm-HOST)
#   TARGETS   LLVM_TARGETS_TO_BUILD (default: X86;PowerPC;Mips;Sparc;ARM;AArch64,
#             Mips for SGI IRIX, Sparc for Solaris, ARM and AArch64 for
#             Windows on ARM)
#   EXPERIMENTAL_TARGETS
#             LLVM_EXPERIMENTAL_TARGETS_TO_BUILD (default: M68k, for AmigaOS,
#             and Z80, for CP/M-80, MOS, for 6502 systems, IA64, for
#             Itanium, SuperH, for SH-3/SH-4 systems, and Alpha, for Windows
#             NT on the Alpha, when the checkout has them)
#   LAUNCHER  compiler launcher, such as ccache (default: ccache if found)
#   JOBS      parallel jobs (default: nproc)
#
# Only the tools the package ships are built and installed
# (LLVM_DISTRIBUTION_COMPONENTS). Both hosts link the C++ runtime statically
# and use no zlib, zstd, libxml2 or terminfo, so the Linux tools need only
# glibc and the Windows ones nothing but Windows.
set -e
host=${1:?usage: build-llvm.sh linux|windows}
: "${LLVM_SRC:?set LLVM_SRC}" "${PREFIX:?set PREFIX}"
WORK=${WORK:-$PWD/build-llvm-$host}
TARGETS=${TARGETS:-X86;PowerPC;Mips;Sparc;ARM;AArch64}
if [ -z "${EXPERIMENTAL_TARGETS+x}" ]; then
  EXPERIMENTAL_TARGETS=M68k
  if [ -d "$LLVM_SRC/llvm/lib/Target/Z80" ]; then
    EXPERIMENTAL_TARGETS="$EXPERIMENTAL_TARGETS;Z80"
  fi
  if [ -d "$LLVM_SRC/llvm/lib/Target/MOS" ]; then
    EXPERIMENTAL_TARGETS="$EXPERIMENTAL_TARGETS;MOS"
  fi
  if [ -d "$LLVM_SRC/llvm/lib/Target/IA64" ]; then
    EXPERIMENTAL_TARGETS="$EXPERIMENTAL_TARGETS;IA64"
  fi
  if [ -d "$LLVM_SRC/llvm/lib/Target/SuperH" ]; then
    EXPERIMENTAL_TARGETS="$EXPERIMENTAL_TARGETS;SuperH"
  fi
  if [ -d "$LLVM_SRC/llvm/lib/Target/Alpha" ]; then
    EXPERIMENTAL_TARGETS="$EXPERIMENTAL_TARGETS;Alpha"
  fi
fi
JOBS=${JOBS:-$(nproc)}
if [ -z "${LAUNCHER+x}" ]; then LAUNCHER=$(command -v ccache || true); fi

components="clang;clang-resource-headers;lld;clang-format;clang-scan-deps"
components="$components;llvm-ar;llvm-ranlib;llvm-lib;llvm-dlltool;llvm-nm"
components="$components;llvm-objcopy;llvm-strip;llvm-objdump;llvm-size"
components="$components;llvm-readobj;llvm-readelf;llvm-rc;llvm-windres"
components="$components;llvm-cxxfilt;llvm-strings;llvm-symbolizer;llvm-ml"
# macOS 11 and later: llvm-lipo joins the arm64 and x86_64 parts of a
# universal program (-fuse-lipo=llvm-lipo in macos11.cfg).
components="$components;llvm-lipo;llvm-install-name-tool;llvm-otool"
# AmigaOS: the driver turns lld's ELF output into a hunk executable with it.
components="$components;llvm-elf2hunk;llvm-elf2tos"
# 6502: the NES and PC Engine drivers run it after linking to write Mesen's
# debug labels (-fpost-link-tool=llvm-mlb).
if [ -d "$LLVM_SRC/llvm/tools/llvm-mlb" ]; then
  components="$components;llvm-mlb"
fi
# AIX PS/2: the driver turns lld's ELF output into a COFF program with it.
if [ -d "$LLVM_SRC/llvm/tools/llvm-elf2coff" ]; then
  components="$components;llvm-elf2coff"
fi
# OS-9/68K and the CD-i: the driver turns lld's ELF output into an OS-9
# program module with it.
if [ -d "$LLVM_SRC/llvm/tools/llvm-elf2os9" ]; then
  components="$components;llvm-elf2os9"
fi
# CP/M-86: the driver turns the linked .COM or .EXE file into a CMD file.
if [ -d "$LLVM_SRC/llvm/tools/llvm-exe2cmd" ]; then
  components="$components;llvm-exe2cmd"
fi

set -- \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_INSTALL_PREFIX="$PREFIX" \
  -DLLVM_ENABLE_PROJECTS="clang;lld" \
  -DLLVM_TARGETS_TO_BUILD="$TARGETS" \
  -DLLVM_EXPERIMENTAL_TARGETS_TO_BUILD="$EXPERIMENTAL_TARGETS" \
  -DLLVM_DISTRIBUTION_COMPONENTS="$components" \
  -DLLVM_ENABLE_ASSERTIONS=OFF \
  -DLLVM_INCLUDE_TESTS=OFF -DLLVM_INCLUDE_BENCHMARKS=OFF \
  -DLLVM_INCLUDE_EXAMPLES=OFF -DLLVM_INCLUDE_DOCS=OFF \
  -DCLANG_INCLUDE_TESTS=OFF -DCLANG_INCLUDE_DOCS=OFF \
  -DLLVM_ENABLE_ZLIB=OFF -DLLVM_ENABLE_ZSTD=OFF -DLLVM_ENABLE_LIBXML2=OFF \
  -DLLVM_ENABLE_LIBEDIT=OFF -DLLVM_ENABLE_LIBPFM=OFF \
  -DLLVM_ENABLE_TERMINFO=OFF -DLLVM_ENABLE_Z3_SOLVER=OFF \
  -DLLVM_ENABLE_BINDINGS=OFF -DCLANG_ENABLE_ARCMT=OFF \
  -DCLANG_ENABLE_STATIC_ANALYZER=OFF -DCLANG_ENABLE_CIR=OFF \
  -DLLVM_PARALLEL_LINK_JOBS=2

if [ -n "$LAUNCHER" ]; then
  set -- "$@" -DCMAKE_C_COMPILER_LAUNCHER="$LAUNCHER" \
    -DCMAKE_CXX_COMPILER_LAUNCHER="$LAUNCHER"
fi

# Both hosts are built with clang and lld. With clang LLVM uses precompiled
# headers, and ccache then gives up on nearly every file ("could not use
# precompiled header") unless told to accept them. These are the settings
# LLVM_CCACHE_BUILD uses: depend mode takes the headers a file used from
# the compiler, so a changed macro is still a miss.
CC=${CC:-clang} CXX=${CXX:-clang++}
case $LAUNCHER in
*ccache*)
  export CCACHE_DEPEND=${CCACHE_DEPEND-1}
  export CCACHE_SLOPPINESS=${CCACHE_SLOPPINESS-pch_defines,time_macros,include_file_mtime,include_file_ctime}
  ;;
esac
set -- "$@" -DCMAKE_C_COMPILER="$CC" -DCMAKE_CXX_COMPILER="$CXX" \
  -DLLVM_USE_LINKER=lld

case $host in
linux)
  set -- "$@" -DCMAKE_EXE_LINKER_FLAGS="-static-libstdc++ -static-libgcc"
  ;;
windows)
  # clang compiles for mingw-w64 with the headers and libraries of the
  # mingw-w64 GCC (posix threads). This is faster than the GCC and GNU ld
  # build, because clang uses precompiled headers and lld links quickly.
  # -pthread links winpthread after libstdc++, which uses it.
  # -femulated-tls matches the thread-local variables of the GCC-built
  # libstdc++ (std::call_once uses them).
  mingw=${MINGW_PREFIX:-x86_64-w64-mingw32}
  native=
  [ -n "$LAUNCHER" ] && native="-DCMAKE_C_COMPILER_LAUNCHER=$LAUNCHER;-DCMAKE_CXX_COMPILER_LAUNCHER=$LAUNCHER"
  set -- "$@" -DCMAKE_SYSTEM_NAME=Windows -DCMAKE_SYSTEM_PROCESSOR=AMD64 \
    -DCMAKE_C_COMPILER_TARGET=$mingw -DCMAKE_CXX_COMPILER_TARGET=$mingw \
    -DCMAKE_ASM_COMPILER_TARGET=$mingw \
    -DCMAKE_C_FLAGS=-femulated-tls -DCMAKE_CXX_FLAGS=-femulated-tls \
    -DCMAKE_RC_COMPILER=$mingw-windres \
    -DCMAKE_FIND_ROOT_PATH=/usr/$mingw \
    -DCMAKE_FIND_ROOT_PATH_MODE_PROGRAM=NEVER \
    -DCMAKE_FIND_ROOT_PATH_MODE_LIBRARY=ONLY \
    -DCMAKE_FIND_ROOT_PATH_MODE_INCLUDE=ONLY \
    -DLLVM_HOST_TRIPLE=x86_64-w64-windows-gnu \
    -DCMAKE_EXE_LINKER_FLAGS="-static -pthread" \
    -DLLVM_USE_SYMLINKS=OFF \
    -DCROSS_TOOLCHAIN_FLAGS_NATIVE="-DCMAKE_C_COMPILER=$CC;-DCMAKE_CXX_COMPILER=$CXX;-DLLVM_USE_LINKER=lld;$native"
  ;;
*)
  echo "unknown host $host" >&2; exit 1 ;;
esac

cmake -G Ninja -S "$LLVM_SRC/llvm" -B "$WORK" "$@"
ninja -C "$WORK" -j"$JOBS" install-distribution-stripped
echo "LLVM ($host) installed in $PREFIX"
