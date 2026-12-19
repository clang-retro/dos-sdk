#!/bin/sh
# Builds the network library (net/: lwIP over a packet driver, with BSD
# sockets) for the DOS sysroots:
#
#   $SYSROOT/lib/<model>/libsocket.a     16-bit (i8086-pc-msdos), each model
#   $SYSROOT32/lib/libsocket.a           32-bit (i386-pc-msdos)
#   include/                             the headers of the library, in both
#
#   BIN        directory with clang and llvm-ar
#   SYSROOT    the i8086-msdos sysroot (empty: no 16-bit build)
#   SYSROOT32  the i386-msdos sysroot (empty: no 32-bit build)
#   WORK       build directory (default: ./build)
#   MODELS     16-bit memory models (default: large huge huge16). The
#              library has more than 64 KiB of code and its buffers do not
#              fit in DGROUP with near data, thus the script builds only
#              the models with far code and far data.
#   JOBS       parallel compiles (default: the number of processors)
set -e
: "${BIN:?set BIN}"
here=$(cd "$(dirname "$0")/.." && pwd)
net=$here/net
WORK=${WORK:-$PWD/build}
JOBS=${JOBS:-$(nproc 2>/dev/null || echo 2)}
[ -f "$net/lwip/src/core/init.c" ] || {
  echo "net/lwip is empty: run git submodule update --init net/lwip" >&2
  exit 1
}

# The lwIP sources: the core, IPv4, IPv6 (32-bit only) and Ethernet.
lwip_srcs() {
  ls "$net"/lwip/src/core/*.c "$net"/lwip/src/core/ipv4/*.c "$net"/lwip/src/netif/ethernet.c
  [ "$1" = 32 ] && ls "$net"/lwip/src/core/ipv6/*.c
  ls "$net"/src/*.c "$net"/src/*.S
}

# The compiler flags for a memory model. huge16 is the huge model with a
# 16-bit size_t, as in Open Watcom. Objects larger than 256 bytes go out
# of DGROUP, which must stay below 64 KiB.
model_flags() {
  case $1 in
    huge16) echo "-mcmodel=huge -msize-t=16 -mlarge-data-threshold=256" ;;
    *) echo "-mcmodel=$1 -mlarge-data-threshold=256" ;;
  esac
}

# build DIR LIB BITS CFLAGS...: compiles the sources into DIR, with
# JOBS compiles at a time, and makes LIB.
build() {
  dir=$1 lib=$2 bits=$3
  shift 3
  rm -rf "$dir"
  mkdir -p "$dir" "$(dirname "$lib")"
  export NET_DIR="$net" OBJ_DIR="$dir"
  lwip_srcs "$bits" | xargs -P "$JOBS" -I{} sh -c '
    src=$1
    shift
    name=$(echo "$src" | sed "s|$NET_DIR/||; s|[/.]|_|g")
    exec "$@" -c "$src" -o "$OBJ_DIR/$name.o"' sh {} \
    "$BIN/clang" "$@" -D_GNU_SOURCE -Os -Wall \
    -I"$net/include" -I"$net/port" -I"$net/lwip/src/include"
  rm -f "$lib"
  "$BIN/llvm-ar" rcs "$lib" "$dir"/*.o
}

# install_headers SYSROOT: copies the headers, and the lwIP license that
# its BSD license asks the binaries to carry.
install_headers() {
  mkdir -p "$1/include" "$1/share/licenses"
  cp -R "$net/include/." "$1/include/"
  cp "$net/lwip/COPYING" "$1/share/licenses/lwIP-license.txt"
}

if [ -n "$SYSROOT" ]; then
  for m in ${MODELS:-large huge huge16}; do
    case $m in large | huge | huge16) ;; *) continue ;; esac
    build "$WORK/net-$m" "$SYSROOT/lib/$m/libsocket.a" 16 \
      --target=i8086-pc-msdos $(model_flags $m) --sysroot="$SYSROOT"
  done
  install_headers "$SYSROOT"
fi
if [ -n "$SYSROOT32" ]; then
  build "$WORK/net-32" "$SYSROOT32/lib/libsocket.a" 32 --target=i386-pc-msdos --sysroot="$SYSROOT32"
  install_headers "$SYSROOT32"
fi
[ -n "$SYSROOT$SYSROOT32" ] || { echo "build-net.sh: set SYSROOT or SYSROOT32" >&2; exit 1; }
echo "libsocket built"
