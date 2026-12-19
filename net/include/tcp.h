/* tcp.h - a WATTCP-compatible API over the socket library (-lsocket).
 *
 * Programs written for the Waterloo TCP library (WATTCP) and Watt-32
 * compile with this header and link with -lsocket. The functions use the
 * BSD sockets of the library, thus a program can use both APIs. This
 * file is our own work, written from the published description of the
 * WATTCP API; it has no WATTCP code.
 *
 * Addresses and ports are in host order, as in WATTCP.
 *
 * Copyright (C) clang-retro contributors.
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception */
#ifndef _WATT_TCP_H_
#define _WATT_TCP_H_
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define WATTCP_VER 0x0112
#define WATTCP_CLONE "clang-retro"

typedef uint8_t byte;
typedef uint16_t word;
typedef uint32_t longword;
typedef uint32_t DWORD;

/* The receive buffer of each socket: the line functions need it. */
#if defined(__I86__)
#define _WATT_BUFSIZE 512
#else
#define _WATT_BUFSIZE 2048
#endif

/* A data handler: the library gives it the data that came in, in place
 * of the receive buffer. It gives the number of bytes that it used. */
typedef int (*dataHandler_t)(void *s, void *data, int len);

/* One socket, TCP or UDP. The fields are private to the library. */
typedef struct _watt_socket {
  int ip_type;            /* tcp_proto, udp_proto or 0 (closed) */
  int fd;                 /* the BSD socket, or -1 */
  int lfd;                /* the listening socket of tcp_listen, or -1 */
  word state;             /* _WATT_* */
  word mode;              /* TCP_MODE_* and UDP_MODE_* */
  longword hisaddr;       /* the remote address */
  word hisport;           /* the remote port */
  word myport;            /* the local port */
  longword timeout;       /* the tick of a time-out, or 0 */
  const char *err_msg;    /* the reason of the last error, or NULL */
  dataHandler_t handler;  /* the data handler, or NULL */
  unsigned rx_len;        /* bytes in rx */
  byte rx[_WATT_BUFSIZE]; /* the receive buffer */
} tcp_Socket;

typedef tcp_Socket udp_Socket;
typedef tcp_Socket sock_type;

#define tcp_proto 6
#define udp_proto 17

/* sock_mode flags. */
#define TCP_MODE_BINARY 0x0000
#define TCP_MODE_ASCII 0x0001
#define UDP_MODE_CHK 0x0000
#define UDP_MODE_NOCHK 0x0002
#define TCP_MODE_NAGLE 0x0000
#define TCP_MODE_NONAGLE 0x0004
#define TCP_MODE_LOCAL 0x0008

/* The local IPv4 address and netmask, in host order (after sock_init). */
extern longword my_ip_addr;
extern longword sin_mask;
/* The time in seconds that the sock_wait macros wait at most when the
 * program gives 0. */
extern int sock_delay;
/* 1 when the program wants debug output (not used). */
extern int debug_on;

/* Starts the network. Gives 0, or an error code (see dosnet_error). */
int sock_init(void);
/* Starts the network. Gives 0, or an error code; does not end the
 * program. Watt-32 name. */
int watt_sock_init(size_t tcp_size, size_t udp_size, size_t time_size);
/* Ends the use of the network (the library also does it at exit). */
void sock_exit(void);

/* Opens a TCP connection to INA:PORT from LPORT (0: any). Gives 1 when
 * the connection starts, or 0. */
int tcp_open(tcp_Socket *s, word lport, longword ina, word port, dataHandler_t handler);
/* Waits for one connection on LPORT from INA:PORT (0: any). Gives 1, or
 * 0. TIMEOUT is in seconds (0: no time-out). */
int tcp_listen(tcp_Socket *s, word lport, longword ina, word port, dataHandler_t handler,
               word timeout);
/* Opens a UDP socket on LPORT to INA:PORT. INA 0 accepts datagrams from
 * any host; 0xffffffff sends to the broadcast address. Gives 1, or 0. */
int udp_open(udp_Socket *s, word lport, longword ina, word port, dataHandler_t handler);

/* Processes the network. Gives 0 when S is closed (or NULL is given
 * and nothing else is open), else 1. */
int tcp_tick(sock_type *s);
/* Gives 1 when the TCP connection is up. */
int sock_established(sock_type *s);
/* Gives the bytes that a read can take now. In ASCII mode, gives 0
 * until a full line came in (or the buffer is full). */
int sock_dataready(sock_type *s);
/* Sets the TCP_MODE_* and UDP_MODE_* flags; gives the old flags. */
word sock_mode(sock_type *s, word mode);
/* Gives the reason of the last error, or NULL. */
const char *sockerr(sock_type *s);
/* Gives the state of the socket as text. */
const char *sockstate(sock_type *s);

/* Reads LEN bytes; waits until they came in or the connection ends.
 * Gives the number of bytes. */
int sock_read(sock_type *s, void *buf, int len);
/* Reads the bytes that came in, up to LEN; does not wait. */
int sock_fastread(sock_type *s, void *buf, int len);
/* Copies the bytes that came in, up to LEN, and keeps them. */
int sock_preread(sock_type *s, void *buf, int len);
/* Writes LEN bytes; waits until the library took them all. */
int sock_write(sock_type *s, const void *buf, int len);
/* Writes the bytes that the library can take now, up to LEN. */
int sock_fastwrite(sock_type *s, const void *buf, int len);
/* Gives the next byte; waits for it. Gives -1 when the connection ends. */
int sock_getc(sock_type *s);
/* Writes one byte. */
int sock_putc(sock_type *s, int c);
/* Copies a full line (without CR and LF) to BUF, up to N-1 bytes; does
 * not wait. Gives the length, or 0 when there is no full line. */
int sock_gets(sock_type *s, char *buf, int n);
/* Writes a string. In ASCII mode, also writes CR LF. Gives its length. */
int sock_puts(sock_type *s, const char *str);
/* Writes formatted text, as printf. */
int sock_printf(sock_type *s, const char *fmt, ...);
/* Sends the data that waits (the library sends at once). */
void sock_flush(sock_type *s);
void sock_noflush(sock_type *s);
void sock_flushnext(sock_type *s);
/* Gives the size that the program asked; the library has its own
 * buffers. */
int sock_setbuf(sock_type *s, byte *buf, unsigned len);
/* The used and free space of the receive buffer. */
int sock_rbused(sock_type *s);
int sock_rbleft(sock_type *s);
int sock_rbsize(sock_type *s);
/* Closes the connection (after the data that waits). */
int sock_close(sock_type *s);
/* Resets the connection at once. */
int sock_abort(sock_type *s);
/* Gives the remote address and port of S. */
longword sock_his_addr(sock_type *s);
word sock_his_port(sock_type *s);

/* Calls FN (if not NULL), lets other programs run and processes the
 * network. */
int sock_yield(tcp_Socket *s, void (*fn)(void));

/* Gives the address of NAME (dotted text or a host name), in host order,
 * or 0. */
longword resolve(const char *name);
/* Writes the dotted text of IP (host order) to S; gives S. */
char *_inet_ntoa(char *s, longword ip);
/* Gives the address of dotted text, in host order, or 0. */
longword _inet_addr(const char *s);

/* Time-outs. The value of set_timeout is a time in milliseconds of the
 * library clock. */
longword set_timeout(unsigned seconds);
int chk_timeout(longword value);
void ip_timer_init(sock_type *s, unsigned seconds);
int ip_timer_expired(sock_type *s);

/* The functions behind the sock_wait macros. They give 0 when the
 * program can go on, else they set *statusptr (1: the connection ended,
 * -1: an error or a time-out) and give 1. */
int _ip_delay0(sock_type *s, int seconds, int (*fn)(void), int *statusptr);
int _ip_delay1(sock_type *s, int seconds, int (*fn)(void), int *statusptr);
int _ip_delay2(sock_type *s, int seconds, int (*fn)(void), int *statusptr);

/* These macros jump to the label sock_err of the program when the
 * connection ends, has an error or a time-out. */
#define sock_wait_established(s, seconds, fn, statusptr)                       \
  do {                                                                         \
    if (_ip_delay0((sock_type *)(s), seconds, (int (*)(void))(fn), statusptr)) \
      goto sock_err;                                                           \
  } while (0)
#define sock_wait_input(s, seconds, fn, statusptr)                             \
  do {                                                                         \
    if (_ip_delay1((sock_type *)(s), seconds, (int (*)(void))(fn), statusptr)) \
      goto sock_err;                                                           \
  } while (0)
#define sock_tick(s, statusptr)                                                \
  do {                                                                         \
    if (!tcp_tick((sock_type *)(s))) {                                         \
      if (statusptr) *(statusptr) = 1;                                         \
      goto sock_err;                                                           \
    }                                                                          \
  } while (0)
#define sock_wait_closed(s, seconds, fn, statusptr)                            \
  do {                                                                         \
    if (_ip_delay2((sock_type *)(s), seconds, (int (*)(void))(fn), statusptr)) \
      goto sock_err;                                                           \
  } while (0)

#ifdef __cplusplus
}
#endif
#endif
