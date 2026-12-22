#!/bin/sh
# Build the size benchmark programs of dos-sdk (bench/size/src) for each
# size-limited target of clang-retro and write $OUT/size-multi.csv with
# the size of each program file.
#
#   T=toolchain SIZESRC=dos-sdk/bench/size/src [MAC=macos-classic sysroot] sh size-multi.sh
set -u
OUT=${OUT:-$PWD/out}
: "${T:?}" "${SIZESRC:?}"
MAC=${MAC:-}
PROGS="hello_c hello_printf hello_iostream strvec virtual except"
CSV=$OUT/size-multi.csv
mkdir -p "$OUT"
echo "target,program,status,file" > "$CSV"

# build TARGET OUTFILE CMD...: run CMD and log the size of OUTFILE.
build() {
  tgt=$1 p=$2 f=$3; shift 3
  if "$@" > "$f.log" 2>&1 && [ -f "$f" ]; then
    echo "$tgt,$p,ok,$(wc -c < "$f" | tr -d ' ')" >> "$CSV"
  else
    echo "$tgt,$p,build-failed," >> "$CSV"
  fi
}

for p in $PROGS; do
  s=$SIZESRC/$p.cpp; [ -f "$s" ] || s=$SIZESRC/$p.c
  eh=; [ $p = except ] && eh=-fexceptions
  cxx=clang++; case $s in *.c) cxx=clang;; esac
  d=$OUT/size; mkdir -p "$d"
  build cpm86-small $p "$d/$p-cpm86.cmd" "$T/bin/$cxx" --target=i8086-unknown-cpm -mcmodel=small -Os $eh "$s" -o "$d/$p-cpm86.cmd"
  build z80-cpm $p "$d/$p-z80.com" "$T/bin/$cxx" --target=z80-unknown-cpm --sysroot="$T/z80-cpm" -Os $eh "$s" -o "$d/$p-z80.com"
  build mos-c64 $p "$d/$p-c64.prg" "$T/bin/mos-c64-$cxx" -Os $eh "$s" -o "$d/$p-c64.prg"
  build amiga $p "$d/$p-amiga" "$T/bin/$cxx" --config=amiga.cfg -Os $eh "$s" -o "$d/$p-amiga"
  build atari $p "$d/$p-atari.tos" "$T/bin/$cxx" --config=atari.cfg -Os $eh "$s" -o "$d/$p-atari.tos"
  build cdi $p "$d/$p-cdi" "$T/bin/$cxx" --config=cdi.cfg -Os $eh "$s" -o "$d/$p-cdi"
  if [ -n "$MAC" ]; then
    build mac68k $p "$d/$p-mac68k.bin" env CLANG="$T/bin/clang" python3 "$MAC/tools/macapp.py" --cpu 68k -o "$d/$p-mac68k.bin" "$s"
  fi
done
echo "Results: $CSV"
