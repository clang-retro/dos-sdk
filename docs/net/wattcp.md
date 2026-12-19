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
| Names | `resolve`, `_inet_ntoa`, `_inet_addr` |
| Time | `set_timeout`, `chk_timeout`, `ip_timer_init`, `ip_timer_expired` |
| Buffers | `sock_setbuf`, `sock_rbused`, `sock_rbleft`, `sock_rbsize`, `sock_flush`, `sock_noflush`, `sock_flushnext` |

Addresses and ports are in host order, as in WATTCP.

The `sock_wait` macros go to the label `sock_err` of the function when
the connection ends, has an error or has a time-out. The status is 1
when the connection ended, and -1 for an error or a time-out.

## Differences from WATTCP

- `inet_ntoa` and `inet_addr` of WATTCP have the names `_inet_ntoa` and
  `_inet_addr`. The BSD functions in `<arpa/inet.h>` keep their names.
- The library sends data at once. `sock_flush`, `sock_noflush` and
  `sock_flushnext` do not change this.
- `sock_setbuf` does not change the buffers. Each socket has a receive
  buffer of 512 bytes (16-bit) or 2048 bytes (32-bit).
- A UDP socket keeps one datagram at a time. A read takes all of the
  datagram. If the buffer of the program is too small, the rest is lost.
- `tcp_listen` accepts one connection. Then it closes the listening
  socket, as WATTCP does.
- The values of `set_timeout` are milliseconds of the library clock, not
  BIOS ticks. Use only `chk_timeout` to compare them.
