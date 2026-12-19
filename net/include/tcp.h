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

/* The size of the receive buffer of each socket, as in WATTCP.
 * sock_setbuf gives a socket a buffer of the program. */
#define tcp_MaxBufSize 2048
#define _WATT_BUFSIZE tcp_MaxBufSize
/* The writes that sock_noflush keeps, at most. */
#define _WATT_TXSIZE 512

/* A data handler: the library gives it the data that came in, in place
 * of the receive buffer. It gives the number of bytes that it used. As
 * in WATTCP, C programs can give a function without a prototype. */
#if defined(__cplusplus) || (defined(__STDC_VERSION__) && __STDC_VERSION__ >= 202311L)
typedef int (*dataHandler_t)(void *s, byte *data, int len);
#else
typedef int (*dataHandler_t)();
#endif

/* One socket, TCP or UDP. Programs can read the fields that WATTCP has
 * (ip_type, hisaddr, hisport, myaddr, myport, rdata, rdatalen,
 * maxrdatalen, err_msg); the other fields are private. */
struct _watt_socket {
  word ip_type;           /* tcp_proto, udp_proto or 0 (closed) */
  const char *err_msg;    /* the reason of the last error, or NULL */
  longword myaddr;        /* the local address */
  word myport;            /* the local port */
  longword hisaddr;       /* the remote address */
  word hisport;           /* the remote port */
  word sock_mode;         /* TCP_MODE_* and UDP_MODE_* */
  byte *rdata;            /* the receive buffer */
  int rdatalen;           /* bytes in rdata */
  int maxrdatalen;        /* the size of rdata */
  int _fd;                /* the BSD socket, or -1 */
  int _lfd;               /* the listening socket of tcp_listen, or -1 */
  word _state;            /* the state */
  longword _timeout;      /* the time-out (set_timeout), or 0 */
  dataHandler_t dataHandler;
  byte _hold;             /* sock_noflush: keep writes in _tx */
  byte _flushnext;        /* sock_flushnext: the next write sends _tx */
  int _txlen;             /* bytes in _tx */
  byte _rx[_WATT_BUFSIZE]; /* the receive buffer, if not sock_setbuf */
  byte _tx[_WATT_TXSIZE];  /* the writes that sock_noflush keeps */
};

typedef struct _watt_socket tcp_Socket;
typedef struct _watt_socket udp_Socket;
/* WATTCP programs use sock_type for both kinds: s->tcp.hisaddr. */
typedef union {
  udp_Socket udp;
  tcp_Socket tcp;
} sock_type;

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

/* When not NULL, sock_init calls it for each key of WATTCP.CFG that the
 * library does not use (NAME in upper case), as in WATTCP. */
extern void (*usr_init)(char *name, char *value);

/* 1 (the default): sock_init writes the reason and ends the program
 * when the network does not start, as WATTCP does. 0: sock_init gives
 * the error code. */
extern int _watt_do_exit;
/* Starts the network. Gives 0, or an error code (see dosnet_error) when
 * _watt_do_exit is 0. */
int sock_init(void);
/* Starts the network. Gives 0, or an error code; does not end the
 * program. Watt-32 name. */
int watt_sock_init(size_t tcp_size, size_t udp_size, size_t time_size);
/* Ends the use of the network (the library also does it at exit). */
void sock_exit(void);

/* Opens a TCP connection to INA:PORT from LPORT (0: any). Gives 1 when
 * the connection starts, or 0. */
int tcp_open(void *s, word lport, longword ina, word port, dataHandler_t handler);
/* Waits for one connection on LPORT from INA:PORT (0: any). Gives 1, or
 * 0. TIMEOUT is in seconds (0: no time-out). */
int tcp_listen(void *s, word lport, longword ina, word port, dataHandler_t handler,
               word timeout);
/* Opens a UDP socket on LPORT to INA:PORT. INA 0 accepts datagrams from
 * any host; 0xffffffff sends to the broadcast address. Gives 1, or 0. */
int udp_open(void *s, word lport, longword ina, word port, dataHandler_t handler);

/* Processes the network. Gives 0 when S is closed (or NULL is given
 * and nothing else is open), else 1. */
int tcp_tick(void *s);
/* Gives 1 when the TCP connection is up. */
int sock_established(void *s);
/* Gives the bytes that a read can take now. In ASCII mode, gives 0
 * until a full line came in (or the buffer is full). */
int sock_dataready(void *s);
/* Sets the TCP_MODE_* and UDP_MODE_* flags; gives the old flags. */
word sock_mode(void *s, word mode);
/* Gives the reason of the last error, or NULL. */
char *sockerr(void *s);
/* Gives the state of the socket as text. */
char *sockstate(void *s);

/* Reads LEN bytes; waits until they came in or the connection ends.
 * Gives the number of bytes. */
int sock_read(void *s, void *buf, int len);
/* Reads the bytes that came in, up to LEN; does not wait. */
int sock_fastread(void *s, void *buf, int len);
/* Copies the bytes that came in, up to LEN, and keeps them. */
int sock_preread(void *s, void *buf, int len);
/* Writes LEN bytes; waits until the library took them all. */
int sock_write(void *s, const void *buf, int len);
/* Writes the bytes that the library can take now, up to LEN. */
int sock_fastwrite(void *s, const void *buf, int len);
/* Gives the next byte; waits for it. Gives -1 when the connection ends. */
int sock_getc(void *s);
/* Writes one byte. */
int sock_putc(void *s, int c);
/* Copies a full line (without CR and LF) to BUF, up to N-1 bytes; does
 * not wait. Gives the length, or 0 when there is no full line. */
int sock_gets(void *s, void *buf, int n);
/* Writes a string. In ASCII mode, also writes CR LF. Gives its length. */
int sock_puts(void *s, const void *str);
/* Writes formatted text, as printf. */
int sock_printf(void *s, const char *fmt, ...);
/* Sends the writes that sock_noflush kept, and sends later writes at
 * once. */
void sock_flush(void *s);
/* Keeps the next writes (up to 512 bytes) until sock_flush, a write
 * after sock_flushnext, or sock_close. */
void sock_noflush(void *s);
/* The next write sends the kept writes with it, and later writes go at
 * once. */
void sock_flushnext(void *s);
/* Gives the socket the receive buffer BUF of LEN bytes (it must stay
 * valid while the socket is open). Gives LEN, or 0. */
int sock_setbuf(void *s, byte *buf, unsigned len);
/* The used and free space of the receive buffer. */
int sock_rbused(void *s);
int sock_rbleft(void *s);
int sock_rbsize(void *s);
/* Closes the connection (after the data that waits). */
int sock_close(void *s);
/* Resets the connection at once. */
int sock_abort(void *s);
/* Datagram mode of a UDP socket: each sock_recv or sock_recv_from gives
 * one datagram. The library keeps the datagrams; it does not use SPACE. */
int sock_recv_init(void *s, void *space, word len);
/* Gives the next datagram (up to LEN bytes) and the sender, or 0 when
 * there is none, or -1 for an error. FLAGS is not used. */
int sock_recv_from(void *s, longword *hisip, word *hisport, void *buffer, int len, word flags);
int sock_recv(void *s, void *buffer, int len, word flags);

/* Gives the remote address and port of S. */
longword sock_his_addr(void *s);
word sock_his_port(void *s);

/* Calls FN (if not NULL), lets other programs run and processes the
 * network. */
int sock_yield(void *s, void (*fn)(void));

/* Gives the address of NAME (dotted text or a host name), in host order,
 * or 0. */
longword resolve(const char *name);
/* Writes the dotted text of IP (host order) to S; gives S. */
char *_inet_ntoa(char *s, longword ip);
/* Gives the address of dotted text, in host order, or 0. */
longword _inet_addr(const char *s);
longword aton(const char *s);
/* Gives the address of dotted text, in host order, or 0 when S is not
 * dotted text. */
longword isaddr(const char *s);
/* Sends an ICMP echo request with the number COUNTNUM to HOST (host
 * order). Gives 1, or 0. */
int _ping(longword host, longword countnum);
/* Gives the ticks from the request to the reply of HOST and the number
 * of the request in *PTR, or 0xffffffff when no reply came. */
longword _chk_ping(longword host, longword *ptr);

/* WATTCP has no BREAK handling here: gives the old mode (0). */
int tcp_cbreak(int mode);

/* inet_ntoa with two arguments is the WATTCP function (_inet_ntoa); with
 * one argument (a struct in_addr) it is the BSD function. */
struct in_addr;
char *_watt_bsd_ntoa(struct in_addr in);
#define _WATT_SEL2(a, b, name, ...) name
#define inet_ntoa(...) _WATT_SEL2(__VA_ARGS__, _inet_ntoa, _watt_bsd_ntoa, )(__VA_ARGS__)

/* Time-outs, in BIOS clock ticks (about 18.2 a second), as in WATTCP.
 * The tick count of the library does not go back at midnight. */
longword set_timeout(unsigned seconds);
int chk_timeout(longword value);
void ip_timer_init(void *s, unsigned seconds);
int ip_timer_expired(void *s);

/* The functions behind the sock_wait macros. They give 0 when the
 * program can go on, else they set *statusptr (1: the connection ended,
 * -1: an error or a time-out) and give 1. */
int _ip_delay0(void *s, int seconds, int (*fn)(void), int *statusptr);
int _ip_delay1(void *s, int seconds, int (*fn)(void), int *statusptr);
int _ip_delay2(void *s, int seconds, int (*fn)(void), int *statusptr);

/* These macros jump to the label sock_err of the program when the
 * connection ends, has an error or a time-out. */
#define sock_wait_established(s, seconds, fn, statusptr)                       \
  do {                                                                         \
    if (_ip_delay0((void *)(s), seconds, (int (*)(void))(fn), statusptr)) \
      goto sock_err;                                                           \
  } while (0)
#define sock_wait_input(s, seconds, fn, statusptr)                             \
  do {                                                                         \
    if (_ip_delay1((void *)(s), seconds, (int (*)(void))(fn), statusptr)) \
      goto sock_err;                                                           \
  } while (0)
#define sock_tick(s, statusptr)                                                \
  do {                                                                         \
    if (!tcp_tick((void *)(s))) {                                         \
      if (statusptr) *(statusptr) = 1;                                         \
      goto sock_err;                                                           \
    }                                                                          \
  } while (0)
#define sock_wait_closed(s, seconds, fn, statusptr)                            \
  do {                                                                         \
    if (_ip_delay2((void *)(s), seconds, (int (*)(void))(fn), statusptr)) \
      goto sock_err;                                                           \
  } while (0)

#ifdef __cplusplus
}
#endif
#endif
