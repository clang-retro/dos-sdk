#!/bin/sh
# Build and run the host tests of the mouse driver (host-test.c) with the
# host C compiler. BENCH=1 runs the decoder benchmark too.
#
#   CC   the host C compiler (default: cc)
set -e
here=$(cd "$(dirname "$0")" && pwd)
src=$here/../../mouse
out=${WORK:-$PWD/build-mouse-host}
mkdir -p "$out"
${CC:-cc} -std=c99 -O2 -Wall -Wextra -Werror -I"$src" "$here/host-test.c" \
  "$src/decode.c" "$src/touchpad.c" "$src/pointer.c" -o "$out/host-test"
"$out/host-test" ${BENCH:+-b}
