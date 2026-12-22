#!/bin/sh
# Build compiler-rt builtins for 32-bit PowerPC Mac OS X into
# <clang resource dir>/lib/darwin/libclang_rt.ppc_osx.a, which clang links
# in place of Apple's libcc_dynamic.a (10.0 to 10.3) and after
# libgcc_s.1.dylib (10.4 and 10.5). With ARCH=i386, build the builtins of
# Intel Mac OS X 10.4 into libclang_rt.osx.a. With ARCH=macos11, build the
# builtins of 64-bit macOS 11 and later (x86_64 and arm64) into
# libclang_rt.osx.a.
#
#   LLVM_SRC  llvm-project checkout     BIN  directory with clang and llvm-ar
#   WORK      build directory (default: ./build-builtins-macosx)
#   DEST      output directory (default: clang's resource dir/lib/darwin)
#   LIBTOOL   Apple's libtool from scripts/build-cctools-ppc.sh (default:
#             powerpc-apple-darwin8-libtool on PATH)
#   SDK       a macosx-sdk sysroot or MacOSX10.4.0.sdk (optional): with it,
#             the library also gets emulated TLS (emutls.c) and the atomic
#             library functions (atomic.c), which thread_local and
#             std::atomic of large types need
#   OSX_VERSION  the oldest version for emutls.c and atomic.c (default:
#             10.4). Set 10.0 with the macosx10.0 sysroot.
#   ARCH      ppc (default) or i386. For i386 (Intel Mac OS X 10.4 to 10.6),
#             the library is libclang_rt.osx.a and has only emulated TLS,
#             the atomic library functions and __eprintf: libgcc_s.1.dylib
#             of the system has the other helpers. i386 needs SDK (the
#             macosx10.4 sysroot of clang-retro/macosx-sdk, or MacOSX10.4u.sdk).
#             For macos11 (64-bit macOS 11 and later), the library is
#             libclang_rt.osx.a with an x86_64 and an arm64 part (joined
#             with llvm-lipo from BIN). It has only the functions that
#             libSystem does not have: __isPlatformVersionAtLeast and
#             the other version checks of @available (os_version_check.c)
#             and the atomic library functions (atomic.c). macos11 needs
#             SDK (the MacOSX.sdk that macosx-sdk's tools/make-macos11.py makes).
#             This library and the i386 library have the same name. To
#             use the two, join them (docs/mac/macos11.md tells how).
#
# The generic helpers use only clang's own headers. The archive
# is made with Apple's libtool because llvm-ar writes the BSD symbol table
# little-endian, and ld64 reads it big-endian for PowerPC.
#
# The generic helpers (64-bit division, float conversions and so on) are
# built for 10.0, so one library serves every version. The IBM double-double
# long double helpers (__gcc_qadd, __fixtfdi, ...) are built for 10.4, where
# long double became 128-bit; code for older versions never calls them.
set -e
: "${LLVM_SRC:?set LLVM_SRC}" "${BIN:?set BIN}"
LIBTOOL=${LIBTOOL:-powerpc-apple-darwin8-libtool}
WORK=${WORK:-$PWD/build-builtins-macosx}
DEST=${DEST:-$("$BIN/clang" -print-resource-dir)/lib/darwin}
src=$LLVM_SRC/compiler-rt/lib/builtins

if [ "${ARCH:-ppc}" = macos11 ]; then
  : "${SDK:?set SDK to the macOS 11 SDK}"
  mkdir -p "$DEST"
  slices=
  for arch in x86_64 arm64; do
    objs=$WORK/objs-$arch
    rm -rf "$objs"
    mkdir -p "$objs"
    for f in os_version_check atomic; do
      "$BIN/clang" --target=$arch-apple-macos11 -isysroot "$SDK" -O2 \
        -c "$src/$f.c" -o "$objs/$f.o"
    done
    rm -f "$WORK/libclang_rt.osx-$arch.a"
    "$BIN/llvm-ar" rcs --format=darwin "$WORK/libclang_rt.osx-$arch.a" "$objs"/*.o
    slices="$slices $WORK/libclang_rt.osx-$arch.a"
  done
  rm -f "$DEST/libclang_rt.osx.a"
  # shellcheck disable=SC2086 # $slices is a list of paths
  "$BIN/llvm-lipo" -create $slices -output "$DEST/libclang_rt.osx.a"
  echo "installed $DEST/libclang_rt.osx.a"
  exit 0
fi
if [ "${ARCH:-ppc}" = i386 ]; then
  : "${SDK:?set SDK to the 10.4 SDK for i386}"
  objs=$WORK/objs-i386
  rm -rf "$objs"
  mkdir -p "$objs" "$DEST"
  for f in emutls atomic; do
    "$BIN/clang" --target=i386-apple-macosx10.4 -isysroot "$SDK" -O2 \
      -c "$src/$f.c" -o "$objs/$f.o"
  done
  # __eprintf, which <assert.h> of the 10.4u SDK calls on Intel too.
  "$BIN/clang" --target=i386-apple-macosx10.4 -isysroot "$SDK" -O2 \
    -c "$(dirname "$0")/../macosx/builtins/eprintf.c" -o "$objs/eprintf.o"
  rm -f "$DEST/libclang_rt.osx.a"
  "$LIBTOOL" -static -o "$DEST/libclang_rt.osx.a" "$objs"/*
  echo "installed $DEST/libclang_rt.osx.a"
  exit 0
fi
# Keep the host's headers out: Linux headers don't describe Mac OS X.
cflags="-ffreestanding -nostdlibinc -mcpu=750"

# The generic helpers, through compiler-rt's own build to get its file list.
cmake -G Ninja -S "$src" -B "$WORK/generic" \
  -DCMAKE_SYSTEM_NAME=Generic -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_C_COMPILER="$BIN/clang" -DCMAKE_ASM_COMPILER="$BIN/clang" \
  -DCMAKE_C_COMPILER_TARGET=powerpc-apple-macosx10.0 \
  -DCMAKE_ASM_COMPILER_TARGET=powerpc-apple-macosx10.0 \
  -DCMAKE_C_FLAGS="$cflags" -DCMAKE_ASM_FLAGS="$cflags" \
  -DCMAKE_AR="$BIN/llvm-ar" -DCMAKE_RANLIB="$BIN/llvm-ranlib" \
  -DCMAKE_NM="$BIN/llvm-nm" \
  -DCMAKE_TRY_COMPILE_TARGET_TYPE=STATIC_LIBRARY \
  -DCOMPILER_RT_DEFAULT_TARGET_ONLY=ON -DCOMPILER_RT_BAREMETAL_BUILD=ON \
  -DCOMPILER_RT_OS_DIR=darwin -DLLVM_CMAKE_DIR="$BIN/../lib/cmake/llvm" \
  >"$WORK.cmake.log"
ninja -C "$WORK/generic" >/dev/null
objs=$WORK/objs
rm -rf "$objs"
mkdir -p "$objs"
(cd "$objs" && "$BIN/llvm-ar" x "$WORK"/generic/lib/darwin/libclang_rt.builtins-powerpc.a)

# The double-double helpers, as libgcc_s.1.dylib has them on 10.4.
for f in divtc3 fixtfdi fixunstfdi floatditf floatunditf gcc_qadd gcc_qdiv \
         gcc_qmul gcc_qsub multc3; do
  "$BIN/clang" --target=powerpc-apple-macosx10.4 $cflags -O2 \
    -fno-builtin -c "$src/ppc/$f.c" -o "$objs/ppc_$f.o"
done

# __eprintf, which <assert.h> calls before 10.4.
"$BIN/clang" --target=powerpc-apple-macosx10.0 $cflags -O2 \
  -c "$(dirname "$0")/../macosx/builtins/eprintf.c" -o "$objs/eprintf.o"

# Emulated TLS and the atomic library functions: they use pthreads, so
# they need the SDK's headers. OSX_VERSION is the oldest version that they
# run on (default 10.4; 10.0 with the macosx10.0 sysroot).
if [ -n "$SDK" ]; then
  for f in emutls atomic; do
    "$BIN/clang" --target=powerpc-apple-macosx${OSX_VERSION:-10.4} -isysroot "$SDK" -mcpu=750 -O2 \
      -c "$src/$f.c" -o "$objs/$f.o"
  done
fi

mkdir -p "$DEST"
rm -f "$DEST/libclang_rt.ppc_osx.a"
"$LIBTOOL" -static -no_warning_for_no_symbols \
  -o "$DEST/libclang_rt.ppc_osx.a" "$objs"/*
echo "installed $DEST/libclang_rt.ppc_osx.a"
