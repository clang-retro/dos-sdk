#!/bin/sh
# qemu-mouse.sh - tests MOUSE.COM in QEMU with FreeDOS. Each test starts
# QEMU, loads the driver with its options, runs MTEST API and MTEST
# EVENTS, and sends motion, buttons and the wheel through the QEMU
# monitor (qemu-host.py).
#
#   qemu-mouse.sh IMAGE BINDIR [TEST...]
#
# IMAGE is a FreeDOS 1.3 hard disk image (the LiteUSB image works).
# BINDIR has MOUSE.COM and MTEST.COM (mouse/build.sh). The tests are:
#   ps2      the QEMU PS/2 mouse (IntelliMouse Explorer: wheel)
#   ps2std   the PS/2 mouse in the standard 3-byte protocol (/M:PS2)
#   imps2    the PS/2 mouse in the IntelliMouse protocol (/M:IMPS2)
#   serial   the QEMU serial mouse on COM1 (/S1)
#   bench    MTEST BENCH: the time of a cursor move in each video mode
# The default is all of them. The script prints the output of each test
# and exits with 1 when a test did not pass. It needs qemu-system-i386,
# mtools and python3.
set -u
[ $# -ge 2 ] || { echo "usage: $0 IMAGE BINDIR [TEST...]" >&2; exit 2; }
IMAGE=$1
BINDIR=$2
shift 2
TESTS=${*:-ps2 ps2std imps2 serial}
HERE=$(cd "$(dirname "$0")" && pwd)
W=$(mktemp -d)
trap 'rm -rf "$W"' EXIT
export MTOOLS_SKIP_CHECK=1
# The partition starts at sector 63 of the LiteUSB image.
OFF=${OFFSET:-32256}
rc=0
pass=0
fail=0

for t in $TESTS; do
  case $t in
    ps2)    opts="/V";          dev="";  mouse="PS/2" ;;
    ps2std) opts="/V /M:PS2";   dev="";  mouse="PS/2" ;;
    imps2)  opts="/V /M:IMPS2"; dev="";  mouse="PS/2" ;;
    serial) opts="/V /S1"; dev="-chardev msmouse,id=ms0 -serial chardev:ms0"
            mouse="msmouse" ;;
    bench)  opts="";            dev="";  mouse="none" ;;
    *) echo "unknown test $t"; rc=1; continue ;;
  esac
  cp "$IMAGE" "$W/disk.img"
  echo "drive c: file=\"$W/disk.img\" offset=$OFF" > "$W/mtoolsrc"
  export MTOOLSRC="$W/mtoolsrc"
  printf 'SHELL=\\FREEDOS\\BIN\\COMMAND.COM \\FREEDOS\\BIN /E:2048 /P=\\RUN.BAT\r\n' \
    > "$W/FDCONFIG.SYS"
  {
    printf '@ECHO OFF\r\n'
    printf 'MOUSE.COM %s > C:\\DRV.TXT\r\n' "$opts"
    if [ "$t" = bench ]; then
      printf 'MTEST.COM BENCH > C:\\OUT1.TXT\r\n'
      printf 'ECHO ALL PASSED > C:\\OUT2.TXT\r\n'
    else
      printf 'MTEST.COM API > C:\\OUT1.TXT\r\n'
      printf 'MTEST.COM EVENTS 40 > C:\\OUT2.TXT\r\n'
    fi
    printf 'MOUSE.COM /U >> C:\\DRV.TXT\r\n'
    printf '\\FREEDOS\\BIN\\FDAPM POWEROFF\r\n'
  } > "$W/RUN.BAT"
  mcopy -o "$W/FDCONFIG.SYS" "$W/RUN.BAT" c:/
  mcopy -o "$BINDIR/MOUSE.COM" "$BINDIR/MTEST.COM" c:/
  rm -f "$W/mon"
  python3 -I "$HERE/qemu-host.py" "$W/mon" "$mouse" "${QEMU_TIMEOUT:-300}" \
    > "$W/host.txt" 2>&1 &
  host=$!
  # shellcheck disable=SC2086
  timeout "${QEMU_TIMEOUT:-300}" qemu-system-i386 -m 16 \
    -drive file="$W/disk.img",format=raw,if=ide \
    -monitor unix:"$W/mon",server,nowait $dev \
    -display none -no-reboot -vga std >/dev/null 2>&1 || echo "qemu: exit $?"
  kill $host 2>/dev/null
  wait $host 2>/dev/null
  echo "=== $t"
  grep -a "Mouse #\|cycles sent\|no monitor" "$W/host.txt" | sed 's/^/  host: /'
  ok=1
  for f in DRV OUT1 OUT2; do
    if mcopy -o "c:/$f.TXT" "$W/$f.txt" 2>/dev/null; then
      tr -d '\r' < "$W/$f.txt" | sed 's/^/  /'
    else
      echo "  ($f.TXT: no output)"
      ok=0
    fi
  done
  for f in OUT1 OUT2; do
    [ "$t" = bench ] && [ $f = OUT1 ] && continue
    grep -q "ALL PASSED" "$W/$f.txt" 2>/dev/null || ok=0
  done
  if [ $ok = 1 ]; then
    pass=$((pass + 1))
  else
    fail=$((fail + 1))
    rc=1
  fi
done
echo "$pass passed, $fail failed"
exit $rc
