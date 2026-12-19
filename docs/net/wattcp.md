# WATTCP API

`<tcp.h>` gives the API of the Waterloo TCP library (WATTCP) and of
Watt-32. A program written for that API compiles with this header and
links with `-lsocket`:

```
clang --target=i8086-pc-msdos -mcmodel=large telnet.c -lsocket -o telnet.exe
```

The functions use the BSD sockets of the library. Thus a program can use
both APIs. The header and the functions are our own work. We wrote them
from the published description of the API. They have no WATTCP code.

## Configuration

The library reads `WATTCP.CFG`, as WATTCP does. Refer to
[the reference](reference.md#configuration) for the keys that it reads.

## Functions

| Group | Functions |
|---|---|
| Start | `sock_init`, `watt_sock_init`, `sock_exit`, `my_ip_addr`, `sin_mask` |
| Open | `tcp_open`, `tcp_listen`, `udp_open` |
| State | `tcp_tick`, `sock_established`, `sock_dataready`, `sockerr`, `sockstate`, `sock_his_addr`, `sock_his_port` |
| Read | `sock_read`, `sock_fastread`, `sock_preread`, `sock_getc`, `sock_gets` |
| Write | `sock_write`, `sock_fastwrite`, `sock_putc`, `sock_puts`, `sock_printf` |
| Mode | `sock_mode` (`TCP_MODE_ASCII`, `TCP_MODE_BINARY`, `TCP_MODE_NONAGLE`) |
| Close | `sock_close`, `sock_abort` |
| Wait | `sock_wait_established`, `sock_wait_input`, `sock_wait_closed`, `sock_tick`, `sock_yield` |
| Names | `resolve`, `inet_ntoa`, `_inet_ntoa`, `_inet_addr`, `aton`, `isaddr` |
| Ping | `_ping`, `_chk_ping` |
| Datagrams | `sock_recv_init`, `sock_recv`, `sock_recv_from` |
| Time | `set_timeout`, `chk_timeout`, `ip_timer_init`, `ip_timer_expired` |
| Buffers | `sock_setbuf`, `sock_rbused`, `sock_rbleft`, `sock_rbsize`, `sock_flush`, `sock_noflush`, `sock_flushnext` |

Addresses and ports are in host order, as in WATTCP.

The `sock_wait` macros go to the label `sock_err` of the function when
the connection ends, has an error or has a time-out. The status is 1
when the connection ended, and -1 for an error or a time-out.

## Compatibility

The header follows the WATTCP API, so that existing sources compile
without changes:

- The functions take `void *` sockets. A program can give a
  `tcp_Socket *`, a `udp_Socket *` or a `sock_type *`.
- `sock_type` is a union with the members `tcp` and `udp`. The socket
  structure has the fields of WATTCP that programs read: `ip_type`,
  `hisaddr`, `hisport`, `myaddr`, `myport`, `rdata`, `rdatalen`,
  `maxrdatalen`, `sock_mode` and `err_msg`.
- The buffer arguments are `void *`, thus `char *` and `byte *` work, in C
  and in C++.
- `inet_ntoa` with two arguments (a buffer and a host-order address) is
  the WATTCP function. With one `struct in_addr` argument it is the BSD
  function. `aton`, `isaddr`, `_inet_ntoa` and `_inet_addr` are also
  there.
- A data handler can be a function without a prototype, as in WATTCP.
- `set_timeout` gives BIOS clock ticks (about 18.2 a second).
- `sock_setbuf` gives the socket the buffer of the program. The default
  buffer has `tcp_MaxBufSize` (2048) bytes.
- `usr_init` gets the keys of `WATTCP.CFG` that the library does not
  use, in upper case.
- `sock_recv_init`, `sock_recv` and `sock_recv_from` give UDP datagrams
  one at a time.

- `sock_noflush` keeps the next writes (up to 512 bytes) until
  `sock_flush`, a write after `sock_flushnext`, or `sock_close`.
- `sock_init` writes the reason and ends the program when the network
  does not start, as WATTCP does. Set `_watt_do_exit` to 0 to get the
  error code. `watt_sock_init` always gives the error code, as in
  Watt-32.
