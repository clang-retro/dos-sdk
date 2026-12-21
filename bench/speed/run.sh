#!/bin/sh
# Build each speed kernel in src/kernels.c with each toolchain that is
# available, run it in an emulator that counts the work, and write
# $OUT/speed.csv with: toolchain, target, kernel, status, file size,
# work, and the unit of work.
#
# Toolchains (each one is skipped when its variable is unset):
#   T        clang-retro toolchain directory (bin/, sysroots), with the
#            MOS SDK (mos-sdk/build-sdk.sh) and the CP/M-80 sysroots
#            (cpm-sdk/build-sysroot-80.sh) installed in it
#   WATCOM   Open Watcom 2 (DOS small model reference)
#   CC65     cc65 bin directory (6502 reference, sim65)
#   GCC68K   m68k GCC driver, e.g. m68k-linux-gnu-gcc (68000 bare reference)
# Emulators:
#   EMU2     emu2 with the instruction counter (tools/emu2-icount.patch)
#   NTVCM    ntvcm (cpm-sdk/tools/ntvcm) for the Z80 and the 8080
# The 68000 runs use Unicorn (pip install unicorn).
set -u
HERE=$(cd "$(dirname "$0")" && pwd)
OUT=${OUT:-$PWD/out}
KERNELS=${KERNELS:-"null sieve crc32 long mem sort matmul float printf struct"}
T=${T:-} WATCOM=${WATCOM:-} CC65=${CC65:-} GCC68K=${GCC68K:-}
EMU2=${EMU2:-} NTVCM=${NTVCM:-}
SRC=$HERE/src/kernels.c
mkdir -p "$OUT"
CSV=$OUT/speed.csv
echo "toolchain,target,kernel,status,file,work,unit" > "$CSV"

# log TOOLCHAIN TARGET KERNEL STATUS FILE WORK UNIT: add one row.
log() { echo "$1,$2,$3,$4,$5,$6,$7" >> "$CSV"; echo "  $1 $2 $3: $4 $5 $6 $7"; }

# size FILE: print the size of FILE in bytes, or nothing.
size() { [ -f "$1" ] && wc -c < "$1" | tr -d ' '; }

# DOS (8086), clang-retro, small model; emu2 counts bus bytes.
if [ -n "$T" ] && [ -n "$EMU2" ]; then
  d=$OUT/clang-dos; mkdir -p "$d"
  for k in $KERNELS; do
    "$T/bin/clang" --target=i8086-pc-msdos -mcmodel=small -Os -DKERNEL=$k "$SRC" -o "$d/$k.exe" 2> "$d/$k.log" ||
      { log clang dos-small $k build-failed "" "" ""; continue; }
    (cd "$d" && EMU2_ICOUNT=$d/$k.cnt "$EMU2" $k.exe < /dev/null | tr -d '\r' > $k.out)
    set -- $(cat "$d/$k.cnt")
    log clang dos-small $k ok "$(size "$d/$k.exe")" "$2" bus-bytes
    log clang dos-small-insns $k ok "$(size "$d/$k.exe")" "$1" instructions
  done
fi
if [ -n "$WATCOM" ] && [ -n "$EMU2" ]; then
  d=$OUT/watcom-dos; mkdir -p "$d"
  for k in $KERNELS; do
    (cd "$d" && WATCOM=$WATCOM INCLUDE=$WATCOM/h PATH=$WATCOM/binl64:$PATH \
      wcl -q -bt=dos -ms -os -s -0 -DKERNEL=$k -fe=$k.exe "$SRC" > $k.log 2>&1) ||
      { log watcom dos-small $k build-failed "" "" ""; continue; }
    (cd "$d" && EMU2_ICOUNT=$d/$k.cnt "$EMU2" $k.exe < /dev/null | tr -d '\r' > $k.out)
    set -- $(cat "$d/$k.cnt")
    log watcom dos-small $k ok "$(size "$d/$k.exe")" "$2" bus-bytes
    log watcom dos-small-insns $k ok "$(size "$d/$k.exe")" "$1" instructions
  done
fi

# 6502: the llvm-mos sim platform and cc65's sim6502; both count cycles.
if [ -n "$T" ] && [ -x "$T/bin/mos-sim" ]; then
  d=$OUT/clang-mos; mkdir -p "$d"
  for k in $KERNELS; do
    "$T/bin/mos-sim-clang" -Os -DKERNEL=$k "$SRC" -o "$d/$k" 2> "$d/$k.log" ||
      { log clang 6502 $k build-failed "" "" ""; continue; }
    c=$("$T/bin/mos-sim" --cycles "$d/$k" 2>&1 > "$d/$k.out" | awk '/cycles/ {print $1}')
    log clang 6502 $k ok "$(size "$d/$k")" "$c" cycles
  done
fi
if [ -n "$CC65" ]; then
  d=$OUT/cc65; mkdir -p "$d"
  for k in $KERNELS; do
    [ $k = float ] && { log cc65 6502 $k no-float "" "" ""; continue; }
    "$CC65/cl65" -t sim6502 -Oirs -DNO_FLOAT -DKERNEL=$k "$SRC" -o "$d/$k" > "$d/$k.log" 2>&1 ||
      { log cc65 6502 $k build-failed "" "" ""; continue; }
    "$CC65/sim65" -c "$d/$k" > "$d/$k.raw" 2>&1
    c=$(awk '/cycles/ {print $1}' "$d/$k.raw"); grep -v cycles "$d/$k.raw" > "$d/$k.out"
    log cc65 6502 $k ok "$(size "$d/$k")" "$c" cycles
  done
fi

# CP/M-80: the Z80 and the 8080 in ntvcm, which counts cycles.
if [ -n "$T" ] && [ -n "$NTVCM" ]; then
  for cpu in z80 i8080; do
    d=$OUT/clang-$cpu; mkdir -p "$d"
    flag=; [ $cpu = i8080 ] && flag=-8
    for k in $KERNELS; do
      "$T/bin/clang" --target=$cpu-unknown-cpm --sysroot="$T/$cpu-cpm" -Os -DKERNEL=$k "$SRC" \
        -o "$d/$k.com" 2> "$d/$k.log" || { log clang $cpu $k build-failed "" "" ""; continue; }
      c=$(cd "$d" && "$NTVCM" $flag -p $k.com 2>&1 | tee $k.out | awk '/cycles:/ {gsub(",", "", $3); print $3}')
      log clang $cpu $k ok "$(size "$d/$k.com")" "$c" cycles
    done
  done
fi

# CD-i (68000, OS-9 modules) in os9run with an instruction counter.
if [ -n "$T" ]; then
  d=$OUT/clang-cdi; mkdir -p "$d"
  for k in $KERNELS; do
    "$T/bin/clang" --config=cdi.cfg -Os -DKERNEL=$k "$SRC" -o "$d/$k" 2> "$d/$k.log" ||
      { log clang cdi $k build-failed "" "" ""; continue; }
    (cd "$d" && OS9RUN=$T/share/clang-retro/os9run.py OS9_ICOUNT=$d/$k.cnt python3 "$HERE/tools/os9count.py" $k | tr -d '\r' > $k.out)
    set -- $(cat "$d/$k.cnt")
    log clang cdi $k ok "$(size "$d/$k")" "$1" instructions
  done
fi

# Bare 68000: the same C (kernels and bare.c) from clang and from GCC,
# linked with the same compiler-rt builtins, run in Unicorn.
bare68k() {
  tc=$1 cc=$2 fl=$3
  d=$OUT/$tc-bare68k; mkdir -p "$d"
  rt=$T/m68k-amigaos/lib/libclang_rt.builtins.a
  $cc $fl -mcpu=68000 -c "$HERE/src/start68k.S" -o "$d/start.o"
  $cc $fl -mcpu=68000 -Os -ffreestanding -c "$HERE/src/bare.c" -o "$d/bare.o"
  for k in $KERNELS; do
    [ $k = printf ] && continue
    $cc $fl -mcpu=68000 -Os -ffreestanding -fno-builtin -DBARE -DKERNEL=$k \
      -c "$SRC" -o "$d/k_$k.o" 2> "$d/$k.log" || { log $tc bare68k $k build-failed "" "" ""; continue; }
    "$T/bin/ld.lld" -m m68kelf --image-base=0 -Ttext=0x1000 -e _start "$d/start.o" \
      "$d/k_$k.o" "$d/bare.o" "$rt" -o "$d/$k.elf"
    "$T/bin/llvm-objcopy" -O binary "$d/$k.elf" "$d/$k.bin"
    set -- $(python3 "$HERE/tools/runbare68k.py" "$d/$k.bin")
    echo "$1" > "$d/$k.out"
    ksize=$("$T/bin/llvm-size" "$d/k_$k.o" | awk 'NR==2 {print $1}')
    log $tc bare68k $k ok "$ksize" "$2" instructions
  done
  log $tc bare68k bare.c ok "$("$T/bin/llvm-size" "$d/bare.o" | awk 'NR==2 {print $1}')" "" code-bytes
}
if [ -n "$T" ]; then
  bare68k clang "$T/bin/clang" --target=m68k-unknown-elf
  [ -n "$GCC68K" ] && bare68k gcc "$GCC68K" -fno-pic
fi
echo "Results: $CSV"
