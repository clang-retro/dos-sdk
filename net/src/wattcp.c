/* wattcp.c - the WATTCP-compatible API (<tcp.h>) over the BSD sockets of
 * the library. Each tcp_Socket holds one non-blocking BSD socket and a
 * receive buffer, which the line functions (sock_gets) need.
 *
 * Our own work, from the published description of the WATTCP API.
 *
 * Copyright (C) clang-retro contributors.
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception */
/* <arpa/inet.h> before <tcp.h>: tcp.h makes inet_ntoa a macro. */
#include <arpa/inet.h>
#include <tcp.h>

#include <dosnet.h>
#include <errno.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <unistd.h>

#undef inet_ntoa

/* The socket structure, as the library uses it. */
typedef struct _watt_socket ws;

/* The library clock in milliseconds (netif.c). */
uint32_t sys_now(void);

/* The states of a socket. */
enum {
  _WATT_CLOSED,
  _WATT_LISTEN,
  _WATT_CONNECTING,
  _WATT_ESTABLISHED,
  _WATT_CLOSING, /* the peer ended its data; data can stay in rx */
  _WATT_UDP
};

longword my_ip_addr;
longword sin_mask;
int sock_delay = 30;
int debug_on;
void (*usr_init)(char *name, char *value);

/* Datagram mode (sock_recv_init): fill leaves the datagrams in the BSD
 * socket. */
#define _WATT_DGRAM 0x8000

/* Sets the error of S and gives 0. */
static int fail(ws *s, const char *msg) {
  s->err_msg = msg;
  return 0;
}

/* Makes FD non-blocking. */
static void nonblock(int fd) {
  int on = 1;
  ioctl(fd, FIONBIO, &on);
}

/* Fills a sockaddr_in from a host-order address and port. */
static void make_addr(struct sockaddr_in *a, longword ip, word port) {
  memset(a, 0, sizeof(*a));
  a->sin_family = AF_INET;
  a->sin_addr.s_addr = htonl(ip);
  a->sin_port = htons(port);
}

/* Starts a socket structure: no descriptors, no data. */
static void reset(ws *s, int type, dataHandler_t handler) {
  memset(s, 0, offsetof(ws, _rx));
  s->ip_type = type;
  s->_fd = s->_lfd = -1;
  s->dataHandler = handler;
  s->rdata = s->_rx;
  s->maxrdatalen = (int)sizeof(s->_rx);
  s->myaddr = my_ip_addr;
}

int _watt_do_exit = 1;

int sock_init(void) {
  dosnet_config_hook = usr_init;
  int r = dosnet_init();
  my_ip_addr = ntohl(dosnet_ipaddr());
  sin_mask = ntohl(dosnet_netmask());
  if (r == 0) return 0;
  if (_watt_do_exit) {
    static const char *const why[] = {"", "No packet driver found", "DHCP gave no address",
                                      "Bad value in WATTCP.CFG"};
    fprintf(stderr, "sock_init: %s\n",
            dosnet_error > 0 && dosnet_error < 4 ? why[dosnet_error] : "error");
    exit(3);
  }
  return dosnet_error;
}

int watt_sock_init(size_t tcp_size, size_t udp_size, size_t time_size) {
  (void)tcp_size;
  (void)udp_size;
  (void)time_size;
  /* Watt-32: watt_sock_init gives the error and does not exit. */
  int keep = _watt_do_exit;
  _watt_do_exit = 0;
  int r = sock_init();
  _watt_do_exit = keep;
  return r;
}

/* The library ends the network at exit; nothing to do here. */
void sock_exit(void) {}

int tcp_open(void *vs, word lport, longword ina, word port, dataHandler_t handler) {
  ws *s = vs;
  reset(s, tcp_proto, handler);
  s->_fd = socket(AF_INET, SOCK_STREAM, 0);
  if (s->_fd < 0) return fail(s, "No socket");
  nonblock(s->_fd);
  struct sockaddr_in a;
  if (lport) {
    make_addr(&a, 0, lport);
    if (bind(s->_fd, (struct sockaddr *)&a, sizeof(a)) < 0) return fail(s, "Port in use");
  }
  s->hisaddr = ina;
  s->hisport = port;
  s->myport = lport;
  make_addr(&a, ina, port);
  if (connect(s->_fd, (struct sockaddr *)&a, sizeof(a)) < 0 && errno != EINPROGRESS &&
      errno != EWOULDBLOCK) {
    close(s->_fd);
    s->_fd = -1;
    return fail(s, "Connection refused");
  }
  s->_state = _WATT_CONNECTING;
  return 1;
}

int tcp_listen(void *vs, word lport, longword ina, word port, dataHandler_t handler,
               word timeout) {
  ws *s = vs;
  reset(s, tcp_proto, handler);
  s->_lfd = socket(AF_INET, SOCK_STREAM, 0);
  if (s->_lfd < 0) return fail(s, "No socket");
  int on = 1;
  setsockopt(s->_lfd, SOL_SOCKET, SO_REUSEADDR, &on, sizeof(on));
  nonblock(s->_lfd);
  struct sockaddr_in a;
  make_addr(&a, 0, lport);
  if (bind(s->_lfd, (struct sockaddr *)&a, sizeof(a)) < 0 || listen(s->_lfd, 1) < 0) {
    close(s->_lfd);
    s->_lfd = -1;
    return fail(s, "Port in use");
  }
  s->hisaddr = ina;
  s->hisport = port;
  s->myport = lport;
  s->_state = _WATT_LISTEN;
  if (timeout) ip_timer_init(s, timeout);
  return 1;
}

int udp_open(void *vs, word lport, longword ina, word port, dataHandler_t handler) {
  ws *s = vs;
  reset(s, udp_proto, handler);
  s->_fd = socket(AF_INET, SOCK_DGRAM, 0);
  if (s->_fd < 0) return fail(s, "No socket");
  nonblock(s->_fd);
  if (ina == 0xffffffffUL) {
    int on = 1;
    setsockopt(s->_fd, SOL_SOCKET, SO_BROADCAST, &on, sizeof(on));
  }
  struct sockaddr_in a;
  make_addr(&a, 0, lport);
  if (bind(s->_fd, (struct sockaddr *)&a, sizeof(a)) < 0) {
    close(s->_fd);
    s->_fd = -1;
    return fail(s, "Port in use");
  }
  s->hisaddr = ina;
  s->hisport = port;
  s->myport = lport;
  s->_state = _WATT_UDP;
  return 1;
}

/* Accepts the connection of a listening socket that matches the remote
 * address and port that tcp_listen asked for. */
static void take_connection(ws *s) {
  struct sockaddr_in a;
  socklen_t len = sizeof(a);
  int fd = accept(s->_lfd, (struct sockaddr *)&a, &len);
  if (fd < 0) return;
  if ((s->hisaddr && ntohl(a.sin_addr.s_addr) != s->hisaddr) ||
      (s->hisport && ntohs(a.sin_port) != s->hisport)) {
    close(fd);
    return;
  }
  close(s->_lfd);
  s->_lfd = -1;
  nonblock(fd);
  s->_fd = fd;
  s->hisaddr = ntohl(a.sin_addr.s_addr);
  s->hisport = ntohs(a.sin_port);
  s->_timeout = 0;
  s->_state = _WATT_ESTABLISHED;
}

/* Moves the data that came in to the receive buffer, or to the data
 * handler. Marks the end of the connection. */
static void fill(ws *s) {
  if (s->_fd < 0) return;
  if (s->_state == _WATT_UDP) {
    /* One datagram at a time; none in datagram mode. */
    if (s->rdatalen || (s->sock_mode & _WATT_DGRAM)) return;
    struct sockaddr_in a;
    socklen_t len = sizeof(a);
    ssize_t n = recvfrom(s->_fd, s->rdata, (unsigned)s->maxrdatalen, 0, (struct sockaddr *)&a, &len);
    if (n <= 0) return;
    longword from = ntohl(a.sin_addr.s_addr);
    if (s->hisaddr && s->hisaddr != 0xffffffffUL && from != s->hisaddr) return;
    if (!s->hisaddr || s->hisaddr == 0xffffffffUL) {
      /* An open UDP socket answers the host that sent the datagram. */
      s->hisaddr = from;
      s->hisport = ntohs(a.sin_port);
    }
    s->rdatalen = (unsigned)n;
  } else if (s->_state == _WATT_ESTABLISHED) {
    while (s->rdatalen < (unsigned)s->maxrdatalen) {
      ssize_t n = recv(s->_fd, s->rdata + s->rdatalen, (unsigned)s->maxrdatalen - s->rdatalen, 0);
      if (n > 0) {
        s->rdatalen += (unsigned)n;
        continue;
      }
      if (n == 0) {
        s->_state = _WATT_CLOSING;
      } else if (errno != EWOULDBLOCK && errno != EAGAIN) {
        s->_state = _WATT_CLOSING;
        s->err_msg = "Connection reset";
      }
      break;
    }
  } else {
    return;
  }
  if (s->dataHandler && s->rdatalen) {
    int used = ((int (*)(void *, byte *, int))s->dataHandler)(s, s->rdata, (int)s->rdatalen);
    if (used < 0 || (unsigned)used >= s->rdatalen) used = (int)s->rdatalen;
    memmove(s->rdata, s->rdata + used, s->rdatalen - (unsigned)used);
    s->rdatalen -= (unsigned)used;
  }
}

/* Checks a connection that is starting: it is up, or it failed. */
static void check_connect(ws *s) {
  int err = 0;
  socklen_t len = sizeof(err);
  struct pollfd p = {s->_fd, POLLOUT, 0};
  if (poll(&p, 1, 0) <= 0) return;
  getsockopt(s->_fd, SOL_SOCKET, SO_ERROR, &err, &len);
  if (err) {
    s->_state = _WATT_CLOSED;
    s->err_msg = err == ECONNREFUSED ? "Connection refused" : "Connection failed";
    close(s->_fd);
    s->_fd = -1;
  } else {
    s->_state = _WATT_ESTABLISHED;
    s->_timeout = 0;
  }
}

int tcp_tick(void *vs) {
  ws *s = vs;
  dosnet_poll();
  if (!s) return 1;
  switch (s->_state) {
  case _WATT_LISTEN:
    take_connection(s);
    if (s->_state == _WATT_LISTEN && ip_timer_expired(s)) {
      sock_abort(s);
      s->err_msg = "Timeout";
    }
    break;
  case _WATT_CONNECTING:
    check_connect(s);
    break;
  case _WATT_ESTABLISHED:
  case _WATT_UDP:
    fill(s);
    break;
  }
  /* A closing socket stays open while the program can read data. */
  if (s->_state == _WATT_CLOSING && s->rdatalen == 0) {
    close(s->_fd);
    s->_fd = -1;
    s->_state = _WATT_CLOSED;
  }
  return s->_state != _WATT_CLOSED;
}

int sock_established(void *vs) {
  ws *s = vs;
  tcp_tick(s);
  return s->_state == _WATT_ESTABLISHED || s->_state == _WATT_CLOSING || s->_state == _WATT_UDP;
}

/* Gives the length of the first line in rx with its end (CR LF, LF or
 * CR), or 0 when there is no full line. */
static unsigned line_len(ws *s) {
  for (unsigned i = 0; i < s->rdatalen; i++)
    if (s->rdata[i] == '\n' || s->rdata[i] == '\r') return i + 1;
  return 0;
}

int sock_dataready(void *vs) {
  ws *s = vs;
  fill(s);
  if ((s->sock_mode & TCP_MODE_ASCII) && s->rdatalen < (unsigned)s->maxrdatalen && s->_state != _WATT_CLOSING)
    return line_len(s) ? (int)s->rdatalen : 0;
  return (int)s->rdatalen;
}

word sock_mode(void *vs, word mode) {
  ws *s = vs;
  word old = s->sock_mode;
  s->sock_mode = (word)((mode & ~_WATT_DGRAM) | (old & _WATT_DGRAM));
  if (s->_fd >= 0 && s->ip_type == tcp_proto) {
    int on = (mode & TCP_MODE_NONAGLE) != 0;
    setsockopt(s->_fd, IPPROTO_TCP, TCP_NODELAY, &on, sizeof(on));
  }
  return (word)(old & ~_WATT_DGRAM);
}

char *sockerr(void *vs) {
  ws *s = vs;
  return (char *)s->err_msg;
}

char *sockstate(void *vs) {
  ws *s = vs;
  static char text[16];
  const char *t;
  switch (s->_state) {
  case _WATT_LISTEN: t = "Listen";
    break;
  case _WATT_CONNECTING: t = "SynSent";
    break;
  case _WATT_ESTABLISHED: t = "Established";
    break;
  case _WATT_CLOSING: t = "CloseWait";
    break;
  case _WATT_UDP: t = "UDP Socket";
    break;
  default: t = "Closed";
  }
  strcpy(text, t);
  return text;
}

/* Takes up to LEN bytes from rx into BUF; keeps them when PEEK. */
static int take(ws *s, void *buf, int len, int peek) {
  unsigned n = len < 0 ? 0 : (unsigned)len;
  if (n > s->rdatalen) n = s->rdatalen;
  memcpy(buf, s->rdata, n);
  if (!peek) {
    /* The rest of a datagram stays for the next read. */
    s->rdatalen -= (int)n;
    memmove(s->rdata, s->rdata + n, s->rdatalen);
  }
  return (int)n;
}

int sock_fastread(void *vs, void *buf, int len) {
  ws *s = vs;
  fill(s);
  return take(s, buf, len, 0);
}

int sock_preread(void *vs, void *buf, int len) {
  ws *s = vs;
  fill(s);
  return take(s, buf, len, 1);
}

int sock_read(void *vs, void *buf, int len) {
  ws *s = vs;
  int got = 0;
  while (got < len) {
    got += sock_fastread(s, (byte *)buf + got, len - got);
    if (got >= len || s->_state == _WATT_UDP) break;
    if (!tcp_tick(s) || s->_state == _WATT_CLOSING) {
      got += take(s, (byte *)buf + got, len - got, 0);
      break;
    }
    dosnet_idle();
  }
  return got;
}

/* Sends up to LEN bytes at once; gives the number that the stack took. */
static int put(ws *s, const void *buf, int len) {
  if (s->_fd < 0 || len <= 0) return 0;
  ssize_t n;
  if (s->_state == _WATT_UDP) {
    struct sockaddr_in a;
    make_addr(&a, s->hisaddr, s->hisport);
    n = sendto(s->_fd, buf, (size_t)len, 0, (struct sockaddr *)&a, sizeof(a));
  } else {
    n = send(s->_fd, buf, (size_t)len, 0);
  }
  if (n < 0) {
    if (errno != EWOULDBLOCK && errno != EAGAIN) s->err_msg = "Write failed";
    return 0;
  }
  return (int)n;
}

/* Sends the writes that sock_noflush kept; waits until the stack took
 * them, or the connection ends. */
static void send_held(ws *s) {
  while (s->_txlen > 0) {
    int n = put(s, s->_tx, s->_txlen);
    s->_txlen -= n;
    memmove(s->_tx, s->_tx + n, (size_t)s->_txlen);
    if (n == 0) {
      if (!tcp_tick(s) || s->err_msg) {
        s->_txlen = 0;
        break;
      }
      dosnet_idle();
    }
  }
}

int sock_fastwrite(void *vs, const void *buf, int len) {
  ws *s = vs;
  if (s->_fd < 0 || len <= 0) return 0;
  if (s->_state != _WATT_UDP && s->_hold && !s->_flushnext) {
    /* sock_noflush: keep the data, as much as _tx holds. */
    if (s->_txlen + len > (int)sizeof(s->_tx)) send_held(s);
    if (len > (int)sizeof(s->_tx)) return put(s, buf, len);
    memcpy(s->_tx + s->_txlen, buf, (size_t)len);
    s->_txlen += len;
    return len;
  }
  if (s->_flushnext) s->_hold = s->_flushnext = 0;
  send_held(s);
  return put(s, buf, len);
}

int sock_write(void *vs, const void *buf, int len) {
  ws *s = vs;
  int done = 0;
  while (done < len) {
    done += sock_fastwrite(s, (const byte *)buf + done, len - done);
    if (done >= len || s->_state == _WATT_UDP) break;
    if (!tcp_tick(s) || s->err_msg) break;
    dosnet_idle();
  }
  return done;
}

int sock_getc(void *vs) {
  ws *s = vs;
  byte c;
  return sock_read(s, &c, 1) == 1 ? c : -1;
}

int sock_putc(void *vs, int c) {
  ws *s = vs;
  byte b = (byte)c;
  return sock_write(s, &b, 1) == 1 ? c : -1;
}

int sock_gets(void *vs, void *out, int n) {
  ws *s = vs;
  char *buf = out;
  fill(s);
  unsigned len = line_len(s), body;
  if (len) {
    body = len - 1;
    /* CR LF is one line end. */
    if (s->rdata[body] == '\r' && len < s->rdatalen && s->rdata[len] == '\n') len++;
  } else if (s->rdatalen == (unsigned)s->maxrdatalen || (s->rdatalen && s->_state == _WATT_CLOSING)) {
    body = len = s->rdatalen; /* a full buffer or the last line */
  } else {
    return 0;
  }
  unsigned copy = n > 0 && body > (unsigned)(n - 1) ? (unsigned)(n - 1) : body;
  if (n > 0) {
    memcpy(buf, s->rdata, copy);
    buf[copy] = 0;
  }
  s->rdatalen -= len;
  memmove(s->rdata, s->rdata + len, s->rdatalen);
  return (int)copy;
}

int sock_puts(void *vs, const void *text) {
  ws *s = vs;
  const char *str = text;
  int len = (int)strlen(str);
  sock_write(s, str, len);
  if (s->sock_mode & TCP_MODE_ASCII) sock_write(s, "\r\n", 2);
  return len;
}

int sock_printf(void *vs, const char *fmt, ...) {
  ws *s = vs;
  char buf[256];
  va_list ap;
  va_start(ap, fmt);
  int n = vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  if (n < 0) return n;
  if (n >= (int)sizeof(buf)) n = (int)sizeof(buf) - 1;
  return sock_write(s, buf, n);
}

/* The library sends data at once, thus these functions only process the
 * network. */
void sock_flush(void *vs) {
  ws *s = vs;
  s->_hold = s->_flushnext = 0;
  send_held(s);
  tcp_tick(s);
}

void sock_noflush(void *vs) {
  ws *s = vs;
  s->_hold = 1;
  s->_flushnext = 0;
}

void sock_flushnext(void *vs) {
  ws *s = vs;
  s->_flushnext = 1;
}

int sock_setbuf(void *vs, byte *buf, unsigned len) {
  ws *s = vs;
  if (!buf || len == 0 || len > 0x7fff) return 0;
  /* Keep the data that waits, as much as the new buffer holds. */
  if (s->rdatalen > (int)len) s->rdatalen = (int)len;
  memmove(buf, s->rdata, (size_t)s->rdatalen);
  s->rdata = buf;
  s->maxrdatalen = (int)len;
  return (int)len;
}

int sock_rbused(void *vs) {
  ws *s = vs;
  return (int)s->rdatalen;
}
int sock_rbleft(void *vs) {
  ws *s = vs;
  return (int)((unsigned)s->maxrdatalen - s->rdatalen);
}
int sock_rbsize(void *vs) {
  ws *s = vs;
  return (int)(unsigned)s->maxrdatalen;
}

int sock_close(void *vs) {
  ws *s = vs;
  if (s->_state == _WATT_ESTABLISHED) send_held(s);
  if (s->_lfd >= 0) close(s->_lfd);
  if (s->_fd >= 0) close(s->_fd);
  s->_fd = s->_lfd = -1;
  s->rdatalen = 0;
  s->_state = _WATT_CLOSED;
  return 0;
}

int sock_abort(void *vs) {
  ws *s = vs;
  if (s->_fd >= 0 && s->ip_type == tcp_proto) {
    /* A linger time of 0 makes close send a reset. */
    struct linger l = {1, 0};
    setsockopt(s->_fd, SOL_SOCKET, SO_LINGER, &l, sizeof(l));
  }
  return sock_close(s);
}

int sock_recv_init(void *vs, void *space, word len) {
  ws *s = vs;
  (void)space;
  (void)len;
  if (s->_state != _WATT_UDP) return 0;
  s->sock_mode |= _WATT_DGRAM;
  return 1;
}

int sock_recv_from(void *vs, longword *hisip, word *hisport, void *buffer, int len, word flags) {
  ws *s = vs;
  (void)flags;
  if (s->_state != _WATT_UDP || len < 0) return -1;
  dosnet_poll();
  struct sockaddr_in a;
  socklen_t alen = sizeof(a);
  ssize_t n = recvfrom(s->_fd, buffer, (size_t)len, 0, (struct sockaddr *)&a, &alen);
  if (n < 0) return errno == EWOULDBLOCK || errno == EAGAIN ? 0 : -1;
  if (hisip) *hisip = ntohl(a.sin_addr.s_addr);
  if (hisport) *hisport = ntohs(a.sin_port);
  return (int)n;
}

int sock_recv(void *vs, void *buffer, int len, word flags) {
  return sock_recv_from(vs, NULL, NULL, buffer, len, flags);
}

longword sock_his_addr(void *vs) {
  ws *s = vs;
  return s->hisaddr;
}
word sock_his_port(void *vs) {
  ws *s = vs;
  return s->hisport;
}

int sock_yield(void *vs, void (*fn)(void)) {
  ws *s = vs;
  if (fn) fn();
  dosnet_idle();
  tcp_tick(s);
  return 0;
}

longword resolve(const char *name) {
  if (!name || !*name) return 0;
  longword ip = _inet_addr(name);
  if (ip) return ip;
  struct hostent *h = gethostbyname(name);
  if (!h || h->h_addrtype != AF_INET) return 0;
  uint32_t a;
  memcpy(&a, h->h_addr_list[0], sizeof(a));
  return ntohl(a);
}

char *_inet_ntoa(char *s, longword ip) {
  static char own[16];
  if (!s) s = own;
  sprintf(s, "%u.%u.%u.%u", (unsigned)(ip >> 24) & 255, (unsigned)(ip >> 16) & 255,
          (unsigned)(ip >> 8) & 255, (unsigned)ip & 255);
  return s;
}

char *_watt_bsd_ntoa(struct in_addr in) { return inet_ntoa(in); }

longword aton(const char *s) { return _inet_addr(s); }

longword isaddr(const char *s) { return _inet_addr(s); }

int tcp_cbreak(int mode) {
  (void)mode;
  return 0;
}

longword _inet_addr(const char *s) {
  struct in_addr a;
  return inet_aton(s, &a) ? ntohl(a.s_addr) : 0;
}

/* The BIOS clock ticks since the start, from the library clock (one tick
 * is 54.925 ms). */
longword __watt_ticks(void) { return (longword)(((uint64_t)sys_now() * 1000u) / 54925u); }

longword set_timeout(unsigned seconds) {
  /* 0 is "no time-out", thus a time-out is never 0. */
  longword t = __watt_ticks() + ((longword)seconds * 1165u) / 64u;
  return t ? t : 1;
}

int chk_timeout(longword value) { return value && (int32_t)(__watt_ticks() - value) >= 0; }

void ip_timer_init(void *vs, unsigned seconds) {
  ws *s = vs;
  s->_timeout = seconds ? set_timeout(seconds) : 0;
}

int ip_timer_expired(void *vs) {
  ws *s = vs;
  return chk_timeout(s->_timeout);
}

/* The common loop of the sock_wait functions. READY gives 1 when the
 * wait ends without an error. */
static int wait_for(ws *s, int seconds, int (*fn)(void), int *statusptr,
                    int (*ready)(ws *)) {
  ip_timer_init(s, (unsigned)(seconds ? seconds : sock_delay));
  for (;;) {
    int open = tcp_tick(s);
    if (ready(s)) {
      if (statusptr) *statusptr = 0;
      return 0;
    }
    if (!open) {
      if (statusptr) *statusptr = 1;
      return 1;
    }
    if (ip_timer_expired(s)) {
      s->err_msg = "Timeout";
      if (statusptr) *statusptr = -1;
      return 1;
    }
    if (fn && fn()) {
      if (statusptr) *statusptr = -1;
      return 1;
    }
    dosnet_idle();
  }
}

/* sock_wait_established: the connection is up. */
static int is_up(ws *s) {
  return s->_state == _WATT_ESTABLISHED || s->_state == _WATT_CLOSING || s->_state == _WATT_UDP;
}

/* sock_wait_input: data is there. */
static int has_input(ws *s) { return sock_dataready(s) > 0; }

/* sock_wait_closed: never ready; the loop ends when the socket closes. */
static int never(ws *s) {
  (void)s;
  return 0;
}

int _ip_delay0(void *vs, int seconds, int (*fn)(void), int *statusptr) {
  ws *s = vs;
  return wait_for(s, seconds, fn, statusptr, is_up);
}

int _ip_delay1(void *vs, int seconds, int (*fn)(void), int *statusptr) {
  ws *s = vs;
  int r = wait_for(s, seconds, fn, statusptr, has_input);
  /* The peer ended the connection with data that the program can read. */
  if (r && s->rdatalen) return 0;
  return r;
}

/* As in WATTCP, the macro jumps to sock_err also when the connection
 * ends (*statusptr 1), which is the result that the program waits for. */
int _ip_delay2(void *vs, int seconds, int (*fn)(void), int *statusptr) {
  ws *s = vs;
  return wait_for(s, seconds, fn, statusptr, never);
}
