#!/bin/sh
# Build the DOS process kernel: KERNEL.COM (the loader) and the images
# KERNEL.086, KERNEL.286 and KERNEL.386 (tiny model, .COM format).
#
#   BIN      directory with clang
#   SYSROOT  16-bit DOS sysroot from scripts/build-sysroot.sh
#   OUT      output directory (default: ./kernel-bin)
#   LD       the linker, for --ld-path (default: omf-ld, next to clang)
: "${BIN:?set BIN}" "${SYSROOT:?set SYSROOT}"
src=$(cd "$(dirname "$0")" && pwd)
out=${OUT:-$PWD/kernel-bin}
mkdir -p "$out" || exit 1
cc="$BIN/clang --target=i8086-pc-msdos --sysroot=$SYSROOT ${LD:+--ld-path=$LD} -mcmodel=tiny -Os -Wall"
set -e
$cc "$src/loader.c" -o "$out/KERNEL.COM"
for cpu in 86 286 386; do
  # The images are .COM files with another extension: DOS loads a file
  # by its contents, not by its name.
  $cc -DKERNEL_CPU=$cpu "$src/kernel.c" "$src/proc.c" "$src/pipe.c" "$src/xms.c" \
    "$src/entry.S" -o "$out/kernel$cpu.com"
  mv "$out/kernel$cpu.com" "$out/KERNEL.$(printf %03d $cpu)"
done
