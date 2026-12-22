#!/bin/sh
# Build the DOS process kernel (kernel/build.sh) and the test program
# (tests/kernel/check.c), and run them in DOSBox. emu2 delivers IRQ 0 but
# does not keep a program resident (INT 21h 31h), so this test needs
# DOSBox.
#
#   BIN      directory with clang
#   SYSROOT  16-bit DOS sysroot from scripts/build-sysroot.sh
#   LD       the linker, for --ld-path (default: omf-ld, next to clang)
#   DOSBOX   dosbox (default: dosbox on PATH)
#   KERNEL   directory with KERNEL.COM and the images already built
#            (default: build them)
#
# A toolchain package has this script, check.c and kernel.h together in
# one directory, and its sysroot has the kernel in bin.
: "${BIN:?set BIN}" "${SYSROOT:?set SYSROOT}"
DOSBOX=${DOSBOX:-dosbox}
tests=$(cd "$(dirname "$0")" && pwd)
# check.c: in tests/kernel of dos-sdk, or next to this script.
src=$tests/kernel
[ -f "$src/check.c" ] || src=$tests
out=${WORK:-$PWD/build-kernel-tests}
rm -rf "$out/run"
mkdir -p "$out/run" || exit 1
cd "$out" || exit 1

if [ -n "${KERNEL:-}" ]; then
  cp "$KERNEL"/KERNEL.* run/ || exit 1
elif ! OUT="$out/run" sh "$tests/../kernel/build.sh" >build.log 2>&1; then
  echo "FAIL kernel (build)"
  sed 's/^/    /' build.log | head -20
  exit 1
fi
if ! "$BIN/clang" --target=i8086-pc-msdos --sysroot="$SYSROOT" ${LD:+--ld-path=$LD} \
     -mcmodel=small -Os -I"$src" -I"$tests/../kernel" "$src/check.c" -o run/CHECK.EXE >check.log 2>&1; then
  echo "FAIL check (build)"
  sed 's/^/    /' check.log | head -20
  exit 1
fi

# Load, load again, test, status, unload, status, test.
SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy timeout 60 "$DOSBOX" -noconsole \
  -c "mount c $out/run" -c "c:" \
  -c "KERNEL > OUT.TXT" -c "KERNEL >> OUT.TXT" -c "CHECK >> OUT.TXT" \
  -c "KERNEL /S >> OUT.TXT" -c "KERNEL /U >> OUT.TXT" \
  -c "KERNEL /S >> OUT.TXT" -c "CHECK >> OUT.TXT" -c "exit" >dosbox.log 2>&1
tr -d '\r' <run/OUT.TXT >kernel.out 2>/dev/null

pass=0
fail=0
# expect NAME PATTERN: one line of the output matches PATTERN.
expect() {
  if grep -q "$2" kernel.out; then
    pass=$((pass + 1))
  else
    fail=$((fail + 1))
    echo "FAIL $1"
  fi
}
expect load "^Kernel resident\.$"
expect load-again "^The kernel is already resident\.$"
# The kernel counted IRQ 0 while CHECK waited for 3 BIOS clock ticks.
expect ticks "^cpu=[23]86 version=0\.1 ticks=[1-9]"
expect status "^KERNEL\.[023]86 version 0\.1, PSP [0-9A-F]*, [0-9]* ticks$"
expect unload "^Kernel unloaded\.$"
expect status-none "^No kernel is resident\.$"
expect check-none "^no kernel$"
[ "$fail" = 0 ] || sed 's/^/    /' kernel.out
echo "$pass passed, $fail failed"
[ "$fail" = 0 ]
