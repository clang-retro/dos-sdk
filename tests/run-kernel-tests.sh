#!/bin/sh
# Build the DOS process kernel (kernel/build.sh) and the test programs
# (tests/kernel/check.c, and fork.c, preempt.c, pipe.c, exec.c, fpu.c and
# idle.c in each memory model and as 32-bit programs), and run them in
# DOSBox. emu2 delivers IRQ 0 but does not keep a program resident
# (INT 21h 31h), so this test needs DOSBox.
#
#   BIN      directory with clang
#   SYSROOT  16-bit DOS sysroot from scripts/build-sysroot.sh
#   LD       the linker, for --ld-path (default: omf-ld, next to clang)
#   DOSBOX   dosbox (default: dosbox on PATH)
#   KERNEL   directory with KERNEL.COM and the images already built
#            (default: build them)
#   SYSROOT32  32-bit DOS sysroot (default: BIN/../i386-msdos)
#   MODELS   memory models of the process tests (default: tiny small
#            medium compact large huge huge16, and dos32 when SYSROOT32
#            is there)
#
# A toolchain package has this script, check.c, the process tests and
# kernel.h together in one directory, and its sysroot has the kernel in bin.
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

pass=0
fail=0
# The plain DOS program that the exec test runs (one build, small model).
if [ -f "$src/exechild.c" ] && ! "$BIN/clang" --target=i8086-pc-msdos --sysroot="$SYSROOT" \
     ${LD:+--ld-path=$LD} -mcmodel=small -Os "$src/exechild.c" -o run/EXECHILD.EXE \
     >exechild.log 2>&1; then
  fail=$((fail + 1))
  echo "FAIL exechild (build)"
  sed 's/^/    /' exechild.log | head -20
fi
# DOSBox runs only a small number of -c commands, so the steps go in
# RUN.BAT: load, load again, test, the process tests, status, unload,
# status, test.
printf '%s\r\n' "KERNEL > OUT.TXT" "KERNEL >> OUT.TXT" "CHECK >> OUT.TXT" >run/RUN.BAT
# The process tests in each model: a letter for the test and the model
# number name the program (F0.COM for fork.c in tiny, R1.EXE for
# preempt.c in small) and its output (F0.TXT, R1.TXT). A test that is not
# there (an older package) is left out.
# The model dos32 is a 32-bit DOS program (DOS/32A), where the kernel is a
# part of the C library: it runs when the i386-msdos sysroot (SYSROOT32)
# is there.
sys32=${SYSROOT32:-$BIN/../i386-msdos}
models=${MODELS:-tiny small medium compact large huge huge16}
[ -n "${MODELS:-}" ] || [ ! -d "$sys32" ] || models="$models dos32"
runs=
for tl in fork:F preempt:R pipe:I exec:X fpu:N idle:D; do
  t=${tl%%:*} l=${tl#*:}
  [ -f "$src/$t.c" ] || continue
  n=0
  for m in $models; do
    case $m in tiny) e=com ;; *) e=exe ;; esac
    case $m in
      huge16) cc="--target=i8086-pc-msdos --sysroot=$SYSROOT ${LD:+--ld-path=$LD} -mcmodel=huge -msize-t=16" ;;
      dos32) cc="--target=i386-pc-msdos --sysroot=$sys32" ;;
      *) cc="--target=i8086-pc-msdos --sysroot=$SYSROOT ${LD:+--ld-path=$LD} -mcmodel=$m" ;;
    esac
    # shellcheck disable=SC2086
    if "$BIN/clang" $cc -Os "$src/$t.c" -o "run/$l$n.$e" >"$t-$m.log" 2>&1; then
      runs="$runs $t-$m:$l$n"
      printf '%s\r\n' "$l$n > $l$n.TXT" >>run/RUN.BAT
    else
      fail=$((fail + 1))
      echo "FAIL $t-$m (build)"
      sed 's/^/    /' "$t-$m.log" | head -20
    fi
    n=$((n + 1))
  done
done

printf '%s\r\n' "KERNEL /S >> OUT.TXT" "KERNEL /U >> OUT.TXT" \
  "KERNEL /S >> OUT.TXT" "CHECK >> OUT.TXT" >>run/RUN.BAT
SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy timeout 300 "$DOSBOX" -noconsole \
  -c "mount c $out/run" -c "c:" -c "RUN" -c "exit" >dosbox.log 2>&1
tr -d '\r' <run/OUT.TXT >kernel.out 2>/dev/null
for r in $runs; do
  name=${r%%:*} f=${r#*:}
  if tr -d '\r' <"run/$f.TXT" 2>/dev/null | grep -q "^ALL PASSED$"; then
    pass=$((pass + 1))
  else
    fail=$((fail + 1))
    echo "FAIL $name"
    tr -d '\r' <"run/$f.TXT" 2>/dev/null | grep -v " ok$" | sed 's/^/    /' | head -20
  fi
done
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
expect ticks "^cpu=[23]86 version=[0-9]*\.[0-9]* ticks=[1-9]"
expect status "^KERNEL\.[023]86 version [0-9]*\.[0-9]*, PSP [0-9A-F]*, [0-9]* ticks$"
expect unload "^Kernel unloaded\.$"
expect status-none "^No kernel is resident\.$"
expect check-none "^no kernel$"
[ "$fail" = 0 ] || sed 's/^/    /' kernel.out
echo "$pass passed, $fail failed"
[ "$fail" = 0 ]
