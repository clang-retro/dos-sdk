#!/bin/sh
# qemu-run.sh - runs the network tests on a real network card. The
# script starts QEMU with an NE2000 card and a FreeDOS disk image, loads
# the Crynwr NE2000 packet driver, and runs each test program. The host
# side gives a TCP and UDP echo server and connects to port 7000 of the
# guest through a QEMU port forward.
#
#   qemu-run.sh IMAGE DRIVER PROGRAM.EXE...
#
# IMAGE is a FreeDOS 1.3 hard disk image (the LiteUSB image works).
# DRIVER is NE2000.COM from the Crynwr packet driver collection.
# The script does not change IMAGE: it uses a copy. It prints the output
# of each program and exits with 1 if a program did not print
# "ALL PASSED". It needs qemu-system-i386, mtools and python3.
set -eu
[ $# -ge 3 ] || { echo "usage: $0 IMAGE DRIVER PROGRAM.EXE..." >&2; exit 2; }
IMAGE=$1
DRIVER=$2
shift 2
HERE=$(cd "$(dirname "$0")" && pwd)
W=$(mktemp -d)
trap 'kill $HOSTPID 2>/dev/null || true; rm -rf "$W"' EXIT
HOSTPID=

# The partition starts at sector 63 of the LiteUSB image.
OFF=${OFFSET:-32256}
cp "$IMAGE" "$W/disk.img"
export MTOOLS_SKIP_CHECK=1
echo "drive c: file=\"$W/disk.img\" offset=$OFF" > "$W/mtoolsrc"
export MTOOLSRC="$W/mtoolsrc"

ECHO_PORT=$(python3 -c 'import socket; s=socket.socket(); s.bind(("127.0.0.1",0)); print(s.getsockname()[1])')
FWD_PORT=$(python3 -c 'import socket; s=socket.socket(); s.bind(("127.0.0.1",0)); print(s.getsockname()[1])')

{
  printf 'SHELL=\\FREEDOS\\BIN\\COMMAND.COM \\FREEDOS\\BIN /E:2048 /P=\\RUN.BAT\r\n'
} > "$W/FDCONFIG.SYS"
{
  printf '@ECHO OFF\r\n'
  printf 'SET ECHO_PORT=%s\r\n' "$ECHO_PORT"
  printf 'SET DHCP_TIMEOUT=30\r\n'
  printf 'NE2000.COM 0x60 10 0x300 > C:\\DRV.TXT\r\n'
  i=0
  for p in "$@"; do
    i=$((i + 1))
    printf 'T%d.EXE > C:\\OUT%d.TXT\r\n' "$i" "$i"
  done
  printf '\\FREEDOS\\BIN\\FDAPM POWEROFF\r\n'
} > "$W/RUN.BAT"
mcopy -o "$W/FDCONFIG.SYS" "$W/RUN.BAT" c:/
mcopy -o "$DRIVER" c:/NE2000.COM
i=0
for p in "$@"; do
  i=$((i + 1))
  mcopy -o "$p" "c:/T$i.EXE"
done

python3 -I "$HERE/qemu-host.py" "$ECHO_PORT" "$FWD_PORT" "$#" > "$W/host.txt" 2>&1 &
HOSTPID=$!

timeout "${QEMU_TIMEOUT:-900}" qemu-system-i386 -m 32 \
  -drive file="$W/disk.img",format=raw,if=ide \
  -netdev user,id=n0,hostfwd=tcp:127.0.0.1:$FWD_PORT-:7000 \
  -device ne2k_isa,netdev=n0,iobase=0x300,irq=10 \
  -display none -no-reboot || echo "qemu: exit $?"

kill $HOSTPID 2>/dev/null || true
echo "--- host"
cat "$W/host.txt"
echo "--- driver"
mtype c:/DRV.TXT 2>/dev/null || true
rc=0
i=0
for p in "$@"; do
  i=$((i + 1))
  echo "--- $p"
  if mcopy -o "c:/OUT$i.TXT" "$W/out$i.txt" 2>/dev/null; then
    tr -d '\r' < "$W/out$i.txt"
    grep -q "ALL PASSED" "$W/out$i.txt" || rc=1
  else
    echo "(no output)"
    rc=1
  fi
done
exit $rc
