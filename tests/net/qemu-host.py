"""Host side of qemu-run.sh: a TCP and UDP echo server, and a client
that connects to the guest through the QEMU port forward.

Usage: qemu-host.py ECHO_PORT FORWARD_PORT COUNT
COUNT is the number of guest programs that wait for a connection.
"""
import socket
import sys
import threading
import time


def tcp_echo(port):
    """Echo all bytes of each TCP connection back to the sender."""
    srv = socket.socket()
    srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    srv.bind(("127.0.0.1", port))
    srv.listen(4)
    while True:
        c, _ = srv.accept()
        n = 0
        while True:
            d = c.recv(4096)
            if not d:
                break
            c.sendall(d)
            n += len(d)
        c.close()
        print("tcp echo: %d bytes" % n, flush=True)


def udp_echo(port):
    """Send each UDP datagram back to the sender."""
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.bind(("127.0.0.1", port))
    while True:
        d, a = s.recvfrom(2048)
        s.sendto(d, a)
        print("udp echo: %d bytes" % len(d), flush=True)


def client(port, count):
    """Connect to the guest until COUNT programs sent their line."""
    got = 0
    while got < count:
        try:
            c = socket.create_connection(("127.0.0.1", port), timeout=5)
            d = b""
            while True:
                b = c.recv(256)
                if not b:
                    break
                d += b
            c.close()
            if d:
                got += 1
                print("guest said: %r" % d, flush=True)
        except OSError:
            pass
        time.sleep(1)


def main():
    """Start the servers and the client."""
    echo, fwd, count = int(sys.argv[1]), int(sys.argv[2]), int(sys.argv[3])
    threading.Thread(target=tcp_echo, args=(echo,), daemon=True).start()
    threading.Thread(target=udp_echo, args=(echo,), daemon=True).start()
    client(fwd, count)
    time.sleep(3600)


main()
