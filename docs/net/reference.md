# Networking: reference

This file gives the details of the network library. Read
[the overview](index.md) first.

## Files

| File | Contents |
|---|---|
| `<sysroot>/lib/<model>/libsocket.a` | 16-bit library, for `large`, `huge` and `huge16` |
| `<sysroot>/lib/libsocket.a` | 32-bit library (`i386-msdos`) |
| `<sysroot>/include/dosnet.h` | start of the network, addresses, poll |
| `<sysroot>/include/tcp.h` | the WATTCP API |
| `<sysroot>/include/sys/socket.h`, `netinet/in.h`, `netinet/tcp.h`, `arpa/inet.h`, `netdb.h`, `net/if.h`, `sys/un.h`, `sys/uio.h`, `sys/filio.h`, `sys/sockio.h` | the BSD socket headers |
| `<sysroot>/share/licenses/lwIP-license.txt` | the lwIP license |

The constants in `<sys/socket.h>` have the values of BSD and Winsock.
For example, `SOL_SOCKET` is `0xffff` and `AF_INET6` is 23.

## Configuration

The library reads a file in the format of `WATTCP.CFG`. Thus one file
can configure this library and programs that use WATTCP.

1. If the environment variable `WATTCP.CFG` names a directory, the
   library reads `WATTCP.CFG` in that directory.
2. If the variable names a file, the library reads that file.
3. If the variable is not set, the library reads `WATTCP.CFG` in the
   current directory.
4. If there is no file, the library uses DHCP.

Each line has the format `key = value`. A `#` or `;` starts a comment.
The library reads these keys and ignores the other keys:

| Key | Value |
|---|---|
| `my_ip` | an IPv4 address, or `dhcp` or `bootp` (DHCP) |
| `netmask` | the IPv4 netmask |
| `gateway` | the IPv4 address of the router |
| `nameserver` | a DNS server, IPv4 or IPv6. You can give two. |
| `hostname` | the host name that DHCP sends |

If a value is not correct, `dosnet_init` fails with
`DOSNET_BAD_CONFIG`.

The `HOSTS` file has the format of `/etc/hosts`. The library reads it
from the directory of `WATTCP.CFG`, else from the current directory.
Name lookup reads `HOSTS` first, then it uses DNS.

## Environment variables

| Variable | Use |
|---|---|
| `WATTCP.CFG` | the configuration file, or its directory |
| `PKTINT` | the interrupt of the packet driver, in hexadecimal (for example `60`). Without it, the library examines 0x60 to 0x80. |
| `DHCP_TIMEOUT` | the maximum time for DHCP, in seconds. The default is 15. |

## Start and errors

The first socket call calls `dosnet_init`. A socket on `127.0.0.1` works
without a packet driver. `dosnet_init` gives 0, or -1 and sets
`dosnet_error`:

| Value | Cause |
|---|---|
| `DOSNET_NO_DRIVER` | there is no packet driver |
| `DOSNET_NO_ADDRESS` | DHCP did not give an address in the time limit |
| `DOSNET_BAD_CONFIG` | `WATTCP.CFG` has a value that is not correct |

At exit, the library releases the DHCP address and the handle of the
packet driver.

## Time to process frames

DOS has no network thread. The library processes the frames that come in
and the TCP timers in `dosnet_poll`. Each socket call that waits calls
`dosnet_poll`. A program that does not call a socket function for a long
time must call `dosnet_poll`.

While a call waits, the library calls `dosnet_idle`. On 16-bit DOS,
`dosnet_idle` calls INT 28h and INT 2Fh function 1680h, which give time
to TSR programs and to a multitasker. On 32-bit DOS, it lets other
threads run (`sched_yield`).

## Limits

| | 16-bit | 32-bit |
|---|---|---|
| Sockets | 16 | 64 |
| TCP connections | 8 | 32 |
| lwIP heap | 12 KiB | 256 KiB |
| Receive buffers | 12 | 64 |
| TCP window | 4 segments | 16 segments |
| IPv6 | no | yes |

The 16-bit library keeps its large buffers out of DGROUP
(`-mlarge-data-threshold=256`).

A socket is a file descriptor from 0xc0 (192). `FD_SETSIZE` is 256.

## The packet driver

The library uses the calls `access_type`, `release_type`, `send_pkt`
and `get_address` of the Packet Driver Specification. It asks for all
Ethernet frames (class 1, type 0xffff).

The receiver is a small real-mode routine. The library copies it into
DOS memory with eight slots of 1536 bytes for frames. The driver calls
the receiver at interrupt time. The receiver copies the frame into a
free slot. If no slot is free, it drops the frame and counts it.
`dosnet_poll` takes the frames from the slots. The 16-bit and the
32-bit library use the same receiver. A 32-bit program reaches the DOS
memory at its linear address (DOS/32A maps the first megabyte).

## Tests

| Test | Where it runs | What it does |
|---|---|---|
| `tests/libc/fdops.c` | emu2, DOSBox | descriptors that are not DOS handles, and `fcntl` |
| `tests/net/loopback.c` | emu2, DOSBox | TCP, UDP, `AF_UNIX`, `poll`, `select`, socket options and name lookup on `127.0.0.1` |
| `tests/net/watt.c` | emu2, DOSBox | the WATTCP API: a TCP connection, lines, binary data, UDP, the `sock_wait` macros and a refused connection |
| `tests/net/nettest.c` | QEMU | DHCP, TCP and UDP echo to the host, a connection from the host, and DNS, through a real packet driver |

`tests/run-tests.sh` and `tests/run-dos32-tests.sh` run the first three
tests.

`tests/net/qemu-run.sh` runs `nettest` on a network card:

```
sh tests/net/qemu-run.sh FD13LITE.img NE2000.COM net16.exe net32.exe
```

The script needs a FreeDOS 1.3 disk image, the Crynwr NE2000 packet
driver, `qemu-system-i386`, mtools and Python 3. It changes a copy of the
image. It starts QEMU with an NE2000 card at I/O port 0x300 and IRQ 10.
`tests/net/qemu-host.py` gives the echo servers and connects to the
program through a QEMU port forward. The script does not download the
image or the driver.

## Build

`scripts/build-sysroot.sh` and `scripts/build-sysroot-dos32.sh` call
`scripts/build-net.sh`. Set `NO_NET=1` to leave out the library. The
script needs the submodule:

```
git submodule update --init net/lwip
```

The lwIP configuration is in `net/port/lwipopts.h`. The library uses the
lwIP raw API (`NO_SYS` 1). The socket layer in `net/src` is our own code.
It does not use the socket layer of lwIP, which needs threads.
