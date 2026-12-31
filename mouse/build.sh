#!/bin/sh
# Build the mouse driver MOUSE.COM (tiny model). MTEST=1 builds the test
# program MTEST.COM (tests/mouse) too.
#
#   BIN      directory with clang
#   SYSROOT  16-bit DOS sysroot from scripts/build-sysroot.sh
#   OUT      output directory (default: ./mouse-bin)
#   LD       the linker, for --ld-path (default: omf-ld, next to clang)
: "${BIN:?set BIN}" "${SYSROOT:?set SYSROOT}"
src=$(cd "$(dirname "$0")" && pwd)
out=${OUT:-$PWD/mouse-bin}
mkdir -p "$out" || exit 1
cc="$BIN/clang --target=i8086-pc-msdos --sysroot=$SYSROOT ${LD:+--ld-path=$LD} -mcmodel=tiny -Os -Wall"
set -e
# DOS loads a .COM file by its contents; the upper-case name is the
# usual name on a DOS disk.
$cc "$src/main.c" "$src/int33.c" "$src/cursor.c" "$src/pointer.c" \
  "$src/decode.c" "$src/touchpad.c" "$src/ps2.c" "$src/serial.c" \
  "$src/bus.c" "$src/entry.S" -o "$out/mouse.com"
mv "$out/mouse.com" "$out/MOUSE.COM"
if [ -n "$MTEST" ]; then
  $cc "$src/../tests/mouse/mtest.c" "$src/../tests/mouse/handler.S" \
    -o "$out/mtest.com"
  mv "$out/mtest.com" "$out/MTEST.COM"
fi
