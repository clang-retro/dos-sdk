# Networking

The DOS sysroots have a network library, `libsocket.a`. It gives BSD
sockets to 16-bit and 32-bit DOS programs. The library uses the lwIP
TCP/IP stack and a packet driver for the network card.

## What you get

- TCP and UDP sockets over IPv4. The 32-bit library also has IPv6.
- `poll`, `select` and `pselect`. These functions also accept DOS file
  handles, for example the keyboard.
- `read`, `write`, `close`, `fcntl` and `ioctl` on a socket. A socket is a
  file descriptor (`<sys/fdops.h>` in picolibc).
- `AF_UNIX` stream sockets and `socketpair` in one program.
- Name lookup: `getaddrinfo`, `gethostbyname` and the other `<netdb.h>`
  functions. They use the `HOSTS` file and DNS.
- DHCP, or a fixed address from `WATTCP.CFG`.
- The loopback interface (`127.0.0.1`). It works without a network card.
- The WATTCP API (`<tcp.h>`): `tcp_open`, `sock_puts`, `sock_gets`,
  `sock_wait_established` and the other functions. Programs written for
  WATTCP or Watt-32 compile with it. Refer to [WATTCP API](wattcp.md).

## Build a program

Link with `-lsocket`:

```
clang --target=i8086-pc-msdos -mcmodel=large prog.c -lsocket -o prog.exe
clang --target=i386-pc-msdos prog.c -lsocket -o prog.exe
```

The 16-bit library is for the `large`, `huge` and `huge16` models. The
library has more than 64 KiB of code, and its buffers do not fit in the
64 KiB of near data. Thus it is not for `tiny`, `small`, `compact` and
`medium`.

## Run a program

1. Load the packet driver for the network card, for example
   `NE2000 0x60 10 0x300`.
2. Optional: write a `WATTCP.CFG` file. Without it, the library uses
   DHCP.
3. Start the program.

The first socket call finds the packet driver and gets an address. A
program can call `dosnet_init` (`<dosnet.h>`) first, to show a message
when there is no network.

## More information

- [Reference](reference.md): the configuration, the environment
  variables, the limits of each model, the tests and the design.
- [lwIP](https://savannah.nongnu.org/projects/lwip/) is in `net/lwip`
  (a git submodule). Its BSD license is in
  `share/licenses/lwIP-license.txt` of the sysroot.
