#!/bin/sh
# Build libc++ and libc++abi for 16-bit x86 (i8086), one build per memory
# model, into
#   $SYSROOT/include/c++/v1           headers (the same for every model)
#   $SYSROOT/lib/<model>/libc++.a     C++ library
#   $SYSROOT/lib/<model>/libc++abi.a  C++ ABI support (no exceptions)
#   $SYSROOT/lib/<model>/eh/          the same with C++ exceptions, and
#                                     libunwind.a, for -fexceptions
#   $SYSROOT/lib/win16/<model>/dll/   for 16-bit Windows DLLs in the small
#                                     and medium models (-mwindows-dll)
#   $SYSROOT/lib/win16/<model>/dll/eh/  the same with C++ exceptions, and
#                                     libunwind.a
#   $SYSROOT/lib/os2/<model>/...      the same for 16-bit OS/2 (OS=os2)
#
#   LLVM_SRC  llvm-project checkout     BIN  directory with clang and llvm-ar
#   SYSROOT   sysroot that already has picolibc and the builtins
#   WORK      build directory (default: ./build)
#   MODELS    memory models (default: tiny small medium compact large huge
#             huge16)
#   OS        msdos (default); win16 for $SYSROOT/lib/win16/<model>; os2
#             for $SYSROOT/lib/os2/<model> (16-bit OS/2 1.x); cpm for a
#             CP/M-86 sysroot (cpm-sdk), in $SYSROOT/lib/<model>
#   EH        which builds: "off on" (default), for without and with C++
#             exceptions
#
# Locales, wide characters, <filesystem>, std::random_device (from
# picolibc's getentropy) and the time zone database (in
# libc++experimental.a, with the data in $SYSROOT/share/zoneinfo) are
# built. On DOS and 16-bit OS/2, threads are built too: the cooperative
# threads of picolibc's pthread.h. Windows and CP/M have no threads; their
# programs use the same headers, and <__config_site> turns the threads on
# only when __MSDOS__ or __OS2__ is defined. On
# i8086 the classic locale makes its facets on first use, so that a program
# links only the facets it uses. Unicode support is off: 16-bit systems
# use code pages, not UTF-8, and the Unicode tables of std::format are
# about 14 KB, too much for the tiny model. Thus the width of a string in
# std::format is its length in bytes.
# libc++abi is built with RTTI, which its typeinfo code needs; C++ programs
# default to -fno-exceptions -fno-rtti, and the driver links the eh builds
# for -fexceptions.
set -e
: "${LLVM_SRC:?set LLVM_SRC}" "${BIN:?set BIN}" "${SYSROOT:?set SYSROOT}"
WORK=${WORK:-$PWD/build}
sdk=$(cd "$(dirname "$0")/.." && pwd)
OS=${OS:-msdos}
# The library directory, a tag for the build directories, and the thread
# support (DOS and 16-bit OS/2 have the thread library of picolibc).
case $OS in
  msdos) libdir=$SYSROOT/lib tag= THREADS=ON ;;
  cpm) libdir=$SYSROOT/lib tag=-cpm THREADS=OFF ;;
  os2) libdir=$SYSROOT/lib/$OS tag=-$OS THREADS=ON ;;
  win16) libdir=$SYSROOT/lib/$OS tag=-$OS THREADS=OFF ;;
  *) echo "OS must be msdos, win16, os2 or cpm" >&2; exit 1 ;;
esac
# The time zone database: DOS and 16-bit Windows only. libc++ has no
# place for the database on CP/M-86 and OS/2.
case $OS in
  msdos|win16) tzdb=ON ;;
  *) tzdb=OFF ;;
esac
mkdir -p "$WORK"
headers=
# The compiler flags for a memory model. huge16 is the huge model with a
# 16-bit size_t, as in Open Watcom.
model_flags() {
  case $1 in
    huge16) echo "-mcmodel=huge -msize-t=16" ;;
    *) echo "-mcmodel=$1" ;;
  esac
}
for m in ${MODELS:-tiny small medium compact large huge huge16}; do
# Near-model Windows and OS/2 DLLs need code that keeps escaping locals
# in DGROUP.
dll=
if [ "$OS" = win16 ] || [ "$OS" = os2 ]; then
  case $m in small|medium) dll="dll dlleh" ;; esac
fi
for eh in ${EH:-off on} $dll; do
  # The build with exceptions or for DLLs, its directory and its flags.
  # The exception runtime (libc++abi and the unwinder in the eh build) is
  # built at -Oz, which makes the exception test 0.7 KB smaller in small and
  # 2 KB in large. -Oz makes libc++ and the libc++abi without exceptions a
  # few bytes larger, so they stay at -Os.
  ehopt=
  if [ "$eh" = on ]; then
    b=libcxx$tag-eh-$m dest=$libdir/$m/eh ehflag=-fexceptions EXC=ON ehopt=-Oz
  elif [ "$eh" = dll ]; then
    b=libcxx$tag-dll-$m dest=$libdir/$m/dll ehflag=-mwindows-dll EXC=OFF
  elif [ "$eh" = dlleh ]; then
    b=libcxx$tag-dlleh-$m dest=$libdir/$m/dll/eh
    ehflag="-mwindows-dll -fexceptions" EXC=ON ehopt=-Oz
  else
    b=libcxx$tag-$m dest=$libdir/$m ehflag= EXC=OFF
  fi
  # The demangler's code is close to 64 KiB. With far code it takes
  # several code segments; in the models with one code segment for the
  # whole program it leaves no room for the program.
  case $m in
    tiny|small|compact) demangler=OFF ;;
    *) demangler=ON ;;
  esac
  rm -rf "$WORK/$b" "$WORK/install-$b"
  cmake -G Ninja -S "$LLVM_SRC/runtimes" -B "$WORK/$b" \
    -DLLVM_ENABLE_RUNTIMES="libcxx;libcxxabi" \
    -DCMAKE_SYSTEM_NAME=Generic -DCMAKE_BUILD_TYPE=MinSizeRel \
    -DCMAKE_C_COMPILER="$BIN/clang" -DCMAKE_CXX_COMPILER="$BIN/clang++" \
    -DCMAKE_ASM_COMPILER="$BIN/clang" \
    -DCMAKE_C_COMPILER_TARGET=i8086-pc-$OS \
    -DCMAKE_CXX_COMPILER_TARGET=i8086-pc-$OS \
    -DCMAKE_ASM_COMPILER_TARGET=i8086-pc-$OS \
    -DCMAKE_C_FLAGS="$(model_flags $m) --sysroot=$SYSROOT $ehflag" \
    -DCMAKE_CXX_FLAGS="$(model_flags $m) --sysroot=$SYSROOT -frtti -D_GNU_SOURCE $ehflag" \
    -DCMAKE_AR="$BIN/llvm-ar" -DCMAKE_RANLIB="$BIN/llvm-ranlib" \
    -DCMAKE_NM="$BIN/llvm-nm" \
    -DCMAKE_TRY_COMPILE_TARGET_TYPE=STATIC_LIBRARY \
    -DCMAKE_INSTALL_PREFIX="$WORK/install-$b" \
    -DLIBCXX_ENABLE_SHARED=OFF -DLIBCXX_ENABLE_EXCEPTIONS=$EXC \
    -DLIBCXX_ENABLE_RTTI=$EXC -DLIBCXX_ENABLE_THREADS=$THREADS \
    -DLIBCXX_HAS_PTHREAD_API=$THREADS -DLIBCXX_ENABLE_MONOTONIC_CLOCK=$THREADS \
    -DLIBCXX_ENABLE_LOCALIZATION=ON \
    -DLIBCXX_ENABLE_WIDE_CHARACTERS=ON -DLIBCXX_ENABLE_UNICODE=OFF \
    -DLIBCXX_ENABLE_FILESYSTEM=ON -DLIBCXX_ENABLE_RANDOM_DEVICE=ON \
    -DLIBCXX_ENABLE_TIME_ZONE_DATABASE=$tzdb -DLIBCXX_INCLUDE_BENCHMARKS=OFF \
    -DLIBCXX_INCLUDE_TESTS=OFF -DLIBCXX_USE_COMPILER_RT=ON \
    -DLIBCXX_CXX_ABI=libcxxabi -DRUNTIMES_USE_LIBC=picolibc \
    -DLIBCXXABI_ENABLE_SHARED=OFF -DLIBCXXABI_ENABLE_EXCEPTIONS=$EXC \
    -DLIBCXXABI_ENABLE_THREADS=$THREADS -DLIBCXXABI_HAS_PTHREAD_API=$THREADS \
    -DLIBCXXABI_HAS_CXA_THREAD_ATEXIT_IMPL=$THREADS -DLIBCXXABI_BAREMETAL=ON \
    -DLIBCXXABI_ENABLE_DEMANGLER=$demangler \
    -DLIBCXXABI_NON_DEMANGLING_TERMINATE=ON \
    -DLIBCXXABI_USE_LLVM_UNWINDER=OFF -DLIBCXXABI_USE_COMPILER_RT=ON \
    -DLIBCXXABI_INCLUDE_TESTS=OFF \
    -DLIBCXXABI_ADDITIONAL_COMPILE_FLAGS="$ehopt" >"$WORK/$b.log" 2>&1 ||
    { tail -20 "$WORK/$b.log"; exit 1; }
  ninja -C "$WORK/$b" install-cxx install-cxxabi >>"$WORK/$b.log" 2>&1 ||
    { grep -E 'error:|FAILED:' "$WORK/$b.log" | head -20; exit 1; }
  mkdir -p "$dest"
  cp "$WORK/install-$b/lib/libc++.a" "$WORK/install-$b/lib/libc++abi.a" \
     "$WORK/install-$b/lib/libc++experimental.a" "$dest/"
  # The unwinder: SjLj function contexts (runtime/unwind-sjlj.c).
  if [ "$eh" = on ] || [ "$eh" = dlleh ]; then
    uflags=
    [ "$eh" = dlleh ] && uflags=-mwindows-dll
    "$BIN/clang" --target=i8086-pc-$OS $(model_flags $m) --sysroot="$SYSROOT" \
      -fexceptions -Oz -ffunction-sections $uflags \
      -c "$sdk/runtime/unwind-sjlj.c" -o "$WORK/$b/unwind-sjlj.o"
    rm -f "$dest/libunwind.a"
    "$BIN/llvm-ar" rcs "$dest/libunwind.a" "$WORK/$b/unwind-sjlj.o"
  fi
  # The time zone database is the same for every model. DOS and 16-bit
  # Windows read it from TZDIR or C:\ZONEINFO\.
  if { [ "$OS" = msdos ] || [ "$OS" = win16 ]; } && [ "$eh" = off ]; then
    mkdir -p "$SYSROOT/share/zoneinfo"
    cp "$sdk/zoneinfo/tzdata.zi" "$sdk/zoneinfo/LEAP-SEC.LIS" \
       "$SYSROOT/share/zoneinfo/"
  fi
  # The headers are the same for every model and every system: install
  # them once.
  if [ -z "$headers" ] && [ "$eh" = off ]; then
    headers=1
    mkdir -p "$SYSROOT/include/c++"
    rm -rf "$SYSROOT/include/c++/v1"
    cp -R "$WORK/install-$b/include/c++/v1" "$SYSROOT/include/c++/v1"
    # Windows and CP/M programs use these headers too, but have no
    # threads: select the thread support with __MSDOS__ and __OS2__.
    cs="$SYSROOT/include/c++/v1/__config_site"
    awk '
      /^#define _LIBCPP_HAS_(THREADS|MONOTONIC_CLOCK|THREAD_API_PTHREAD) [01]$/ {
        print "#if defined(__MSDOS__) || defined(__OS2__)"; print $1, $2, 1; print "#else"
        print $1, $2, 0; print "#endif"; next }
      { print }' "$cs" >"$cs.new"
    mv "$cs.new" "$cs"
  fi
done
done
echo "libc++ installed in $libdir/<model>"
