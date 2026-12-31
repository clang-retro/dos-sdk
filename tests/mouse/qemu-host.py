"""Sends mouse motion, buttons and the wheel to a QEMU guest.

Usage: qemu-host.py SOCKET MOUSE SECONDS

SOCKET is the QEMU monitor (a Unix socket). MOUSE is part of the name
of the QEMU mouse that gets the events (for example "PS/2" or
"msmouse"). The script sends the same cycle of events again and again
until SECONDS pass or QEMU stops, so the guest test can start at any
time.
"""
import re
import socket
import sys
import time

# One cycle: right, down, left, up, the three buttons, the wheel.
CYCLE = (["mouse_move 30 0"] * 3 + ["mouse_move 0 20"] * 3 +
         ["mouse_move -30 0"] * 3 + ["mouse_move 0 -20"] * 3 +
         ["mouse_button 1", "mouse_button 0", "mouse_button 2",
          "mouse_button 0", "mouse_button 4", "mouse_button 0",
          "mouse_move 0 0 1", "mouse_move 0 0 -1"])


def connect(path, deadline):
    """Connects to the monitor socket. Returns the socket or None."""
    while time.time() < deadline:
        try:
            s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
            s.connect(path)
            s.settimeout(0.2)
            return s
        except OSError:
            time.sleep(0.2)
    return None


def command(s, cmd):
    """Sends one monitor command and returns the text that comes back."""
    s.sendall((cmd + "\n").encode())
    out = b""
    try:
        while True:
            data = s.recv(4096)
            if not data:
                break
            out += data
            if b"(qemu)" in data:
                break
    except socket.timeout:
        pass
    return out.decode(errors="replace")


def main():
    path, mouse, seconds = sys.argv[1], sys.argv[2], float(sys.argv[3])
    deadline = time.time() + seconds
    s = connect(path, deadline)
    if s is None:
        print("no monitor")
        return
    command(s, "")
    mice = command(s, "info mice")
    print(mice.strip())
    for line in mice.splitlines():
        m = re.search(r"Mouse #(\d+): (.*)", line)
        if m and mouse in m.group(2):
            print(command(s, "mouse_set " + m.group(1)).strip())
    cycles = 0
    try:
        while time.time() < deadline:
            for cmd in CYCLE:
                command(s, cmd)
                time.sleep(0.03)
            cycles += 1
    except OSError:
        pass
    print("cycles sent:", cycles)


if __name__ == "__main__":
    main()
