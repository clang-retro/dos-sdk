/* wattcp.c - the WATTCP-compatible API (<tcp.h>) over the BSD sockets of
 * the library. Each tcp_Socket holds one non-blocking BSD socket and a
 * receive buffer, which the line functions (sock_gets) need.
 *
 * Our own work, from the published description of the WATTCP API.
 *
 * Copyright (C) clang-retro contributors.
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception */
#include <tcp.h>

#include <arpa/inet.h>
#include <dosnet.h>
#include <errno.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <unistd.h>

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

/* Sets the error of S and gives 0. */
static int fail(sock_type *s, const char *msg) {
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
static void reset(sock_type *s, int type, dataHandler_t handler) {
  memset(s, 0, offsetof(sock_type, rx));
  s->ip_type = type;
  s->fd = s->lfd = -1;
  s->handler = handler;
}

int sock_init(void) {
  int r = dosnet_init();
  my_ip_addr = ntohl(dosnet_ipaddr());
  sin_mask = ntohl(dosnet_netmask());
  return r == 0 ? 0 : dosnet_error;
}

int watt_sock_init(size_t tcp_size, size_t udp_size, size_t time_size) {
  (void)tcp_size;
  (void)udp_size;
  (void)time_size;
  return sock_init();
}

/* The library ends the network at exit; nothing to do here. */
void sock_exit(void) {}

int tcp_open(tcp_Socket *s, word lport, longword ina, word port, dataHandler_t handler) {
  reset(s, tcp_proto, handler);
  s->fd = socket(AF_INET, SOCK_STREAM, 0);
  if (s->fd < 0) return fail(s, "No socket");
  nonblock(s->fd);
  struct sockaddr_in a;
  if (lport) {
    make_addr(&a, 0, lport);
    if (bind(s->fd, (struct sockaddr *)&a, sizeof(a)) < 0) return fail(s, "Port in use");
  }
  s->hisaddr = ina;
  s->hisport = port;
  s->myport = lport;
  make_addr(&a, ina, port);
  if (connect(s->fd, (struct sockaddr *)&a, sizeof(a)) < 0 && errno != EINPROGRESS &&
      errno != EWOULDBLOCK) {
    close(s->fd);
    s->fd = -1;
    return fail(s, "Connection refused");
  }
  s->state = _WATT_CONNECTING;
  return 1;
}

int tcp_listen(tcp_Socket *s, word lport, longword ina, word port, dataHandler_t handler,
               word timeout) {
  reset(s, tcp_proto, handler);
  s->lfd = socket(AF_INET, SOCK_STREAM, 0);
  if (s->lfd < 0) return fail(s, "No socket");
  int on = 1;
  setsockopt(s->lfd, SOL_SOCKET, SO_REUSEADDR, &on, sizeof(on));
  nonblock(s->lfd);
  struct sockaddr_in a;
  make_addr(&a, 0, lport);
  if (bind(s->lfd, (struct sockaddr *)&a, sizeof(a)) < 0 || listen(s->lfd, 1) < 0) {
    close(s->lfd);
    s->lfd = -1;
    return fail(s, "Port in use");
  }
  s->hisaddr = ina;
  s->hisport = port;
  s->myport = lport;
  s->state = _WATT_LISTEN;
  if (timeout) ip_timer_init(s, timeout);
  return 1;
}

int udp_open(udp_Socket *s, word lport, longword ina, word port, dataHandler_t handler) {
  reset(s, udp_proto, handler);
  s->fd = socket(AF_INET, SOCK_DGRAM, 0);
  if (s->fd < 0) return fail(s, "No socket");
  nonblock(s->fd);
  if (ina == 0xffffffffUL) {
    int on = 1;
    setsockopt(s->fd, SOL_SOCKET, SO_BROADCAST, &on, sizeof(on));
  }
  struct sockaddr_in a;
  make_addr(&a, 0, lport);
  if (bind(s->fd, (struct sockaddr *)&a, sizeof(a)) < 0) {
    close(s->fd);
    s->fd = -1;
    return fail(s, "Port in use");
  }
  s->hisaddr = ina;
  s->hisport = port;
  s->myport = lport;
  s->state = _WATT_UDP;
  return 1;
}

/* Accepts the connection of a listening socket that matches the remote
 * address and port that tcp_listen asked for. */
static void take_connection(sock_type *s) {
  struct sockaddr_in a;
  socklen_t len = sizeof(a);
  int fd = accept(s->lfd, (struct sockaddr *)&a, &len);
  if (fd < 0) return;
  if ((s->hisaddr && ntohl(a.sin_addr.s_addr) != s->hisaddr) ||
      (s->hisport && ntohs(a.sin_port) != s->hisport)) {
    close(fd);
    return;
  }
  close(s->lfd);
  s->lfd = -1;
  nonblock(fd);
  s->fd = fd;
  s->hisaddr = ntohl(a.sin_addr.s_addr);
  s->hisport = ntohs(a.sin_port);
  s->timeout = 0;
  s->state = _WATT_ESTABLISHED;
}

/* Moves the data that came in to the receive buffer, or to the data
 * handler. Marks the end of the connection. */
static void fill(sock_type *s) {
  if (s->fd < 0) return;
  if (s->state == _WATT_UDP) {
    if (s->rx_len) return; /* one datagram at a time */
    struct sockaddr_in a;
    socklen_t len = sizeof(a);
    ssize_t n = recvfrom(s->fd, s->rx, sizeof(s->rx), 0, (struct sockaddr *)&a, &len);
    if (n <= 0) return;
    longword from = ntohl(a.sin_addr.s_addr);
    if (s->hisaddr && s->hisaddr != 0xffffffffUL && from != s->hisaddr) return;
    if (!s->hisaddr || s->hisaddr == 0xffffffffUL) {
      /* An open UDP socket answers the host that sent the datagram. */
      s->hisaddr = from;
      s->hisport = ntohs(a.sin_port);
    }
    s->rx_len = (unsigned)n;
  } else if (s->state == _WATT_ESTABLISHED) {
    while (s->rx_len < sizeof(s->rx)) {
      ssize_t n = recv(s->fd, s->rx + s->rx_len, sizeof(s->rx) - s->rx_len, 0);
      if (n > 0) {
        s->rx_len += (unsigned)n;
        continue;
      }
      if (n == 0) {
        s->state = _WATT_CLOSING;
      } else if (errno != EWOULDBLOCK && errno != EAGAIN) {
        s->state = _WATT_CLOSING;
        s->err_msg = "Connection reset";
      }
      break;
    }
  } else {
    return;
  }
  if (s->handler && s->rx_len) {
    int used = s->handler(s, s->rx, (int)s->rx_len);
    if (used < 0 || (unsigned)used >= s->rx_len) used = (int)s->rx_len;
    memmove(s->rx, s->rx + used, s->rx_len - (unsigned)used);
    s->rx_len -= (unsigned)used;
  }
}

/* Checks a connection that is starting: it is up, or it failed. */
static void check_connect(sock_type *s) {
  int err = 0;
  socklen_t len = sizeof(err);
  struct pollfd p = {s->fd, POLLOUT, 0};
  if (poll(&p, 1, 0) <= 0) return;
  getsockopt(s->fd, SOL_SOCKET, SO_ERROR, &err, &len);
  if (err) {
    s->state = _WATT_CLOSED;
    s->err_msg = err == ECONNREFUSED ? "Connection refused" : "Connection failed";
    close(s->fd);
    s->fd = -1;
  } else {
    s->state = _WATT_ESTABLISHED;
    s->timeout = 0;
  }
}

int tcp_tick(sock_type *s) {
  dosnet_poll();
  if (!s) return 1;
  switch (s->state) {
  case _WATT_LISTEN:
    take_connection(s);
    if (s->state == _WATT_LISTEN && ip_timer_expired(s)) {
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
  if (s->state == _WATT_CLOSING && s->rx_len == 0) {
    close(s->fd);
    s->fd = -1;
    s->state = _WATT_CLOSED;
  }
  return s->state != _WATT_CLOSED;
}

int sock_established(sock_type *s) {
  tcp_tick(s);
  return s->state == _WATT_ESTABLISHED || s->state == _WATT_CLOSING || s->state == _WATT_UDP;
}

/* Gives the length of the first line in rx with its end (CR LF, LF or
 * CR), or 0 when there is no full line. */
static unsigned line_len(sock_type *s) {
  for (unsigned i = 0; i < s->rx_len; i++)
    if (s->rx[i] == '\n' || s->rx[i] == '\r') return i + 1;
  return 0;
}

int sock_dataready(sock_type *s) {
  fill(s);
  if ((s->mode & TCP_MODE_ASCII) && s->rx_len < sizeof(s->rx) && s->state != _WATT_CLOSING)
    return line_len(s) ? (int)s->rx_len : 0;
  return (int)s->rx_len;
}

word sock_mode(sock_type *s, word mode) {
  word old = s->mode;
  s->mode = mode;
  if (s->fd >= 0 && s->ip_type == tcp_proto) {
    int on = (mode & TCP_MODE_NONAGLE) != 0;
    setsockopt(s->fd, IPPROTO_TCP, TCP_NODELAY, &on, sizeof(on));
  }
  return old;
}

const char *sockerr(sock_type *s) { return s->err_msg; }

const char *sockstate(sock_type *s) {
  switch (s->state) {
  case _WATT_LISTEN: return "Listen";
  case _WATT_CONNECTING: return "SynSent";
  case _WATT_ESTABLISHED: return "Established";
  case _WATT_CLOSING: return "CloseWait";
  case _WATT_UDP: return "UDP Socket";
  default: return "Closed";
  }
}

/* Takes up to LEN bytes from rx into BUF; keeps them when PEEK. */
static int take(sock_type *s, void *buf, int len, int peek) {
  unsigned n = len < 0 ? 0 : (unsigned)len;
  if (n > s->rx_len) n = s->rx_len;
  memcpy(buf, s->rx, n);
  if (!peek) {
    /* A datagram that is longer than the buffer of the program is lost
     * after the read, as with recvfrom. */
    s->rx_len = s->state == _WATT_UDP ? 0 : s->rx_len - n;
    memmove(s->rx, s->rx + n, s->rx_len);
  }
  return (int)n;
}

int sock_fastread(sock_type *s, void *buf, int len) {
  fill(s);
  return take(s, buf, len, 0);
}

int sock_preread(sock_type *s, void *buf, int len) {
  fill(s);
  return take(s, buf, len, 1);
}

int sock_read(sock_type *s, void *buf, int len) {
  int got = 0;
  while (got < len) {
    got += sock_fastread(s, (byte *)buf + got, len - got);
    if (got >= len || s->state == _WATT_UDP) break;
    if (!tcp_tick(s) || s->state == _WATT_CLOSING) {
      got += take(s, (byte *)buf + got, len - got, 0);
      break;
    }
    dosnet_idle();
  }
  return got;
}

int sock_fastwrite(sock_type *s, const void *buf, int len) {
  if (s->fd < 0 || len <= 0) return 0;
  ssize_t n;
  if (s->state == _WATT_UDP) {
    struct sockaddr_in a;
    make_addr(&a, s->hisaddr, s->hisport);
    n = sendto(s->fd, buf, (size_t)len, 0, (struct sockaddr *)&a, sizeof(a));
  } else {
    n = send(s->fd, buf, (size_t)len, 0);
  }
  if (n < 0) {
    if (errno != EWOULDBLOCK && errno != EAGAIN) s->err_msg = "Write failed";
    return 0;
  }
  return (int)n;
}

int sock_write(sock_type *s, const void *buf, int len) {
  int done = 0;
  while (done < len) {
    done += sock_fastwrite(s, (const byte *)buf + done, len - done);
    if (done >= len || s->state == _WATT_UDP) break;
    if (!tcp_tick(s) || s->err_msg) break;
    dosnet_idle();
  }
  return done;
}

int sock_getc(sock_type *s) {
  byte c;
  return sock_read(s, &c, 1) == 1 ? c : -1;
}

int sock_putc(sock_type *s, int c) {
  byte b = (byte)c;
  return sock_write(s, &b, 1) == 1 ? c : -1;
}

int sock_gets(sock_type *s, char *buf, int n) {
  fill(s);
  unsigned len = line_len(s), body;
  if (len) {
    body = len - 1;
    /* CR LF is one line end. */
    if (s->rx[body] == '\r' && len < s->rx_len && s->rx[len] == '\n') len++;
  } else if (s->rx_len == sizeof(s->rx) || (s->rx_len && s->state == _WATT_CLOSING)) {
    body = len = s->rx_len; /* a full buffer or the last line */
  } else {
    return 0;
  }
  unsigned copy = n > 0 && body > (unsigned)(n - 1) ? (unsigned)(n - 1) : body;
  if (n > 0) {
    memcpy(buf, s->rx, copy);
    buf[copy] = 0;
  }
  s->rx_len -= len;
  memmove(s->rx, s->rx + len, s->rx_len);
  return (int)copy;
}

int sock_puts(sock_type *s, const char *str) {
  int len = (int)strlen(str);
  sock_write(s, str, len);
  if (s->mode & TCP_MODE_ASCII) sock_write(s, "\r\n", 2);
  return len;
}

int sock_printf(sock_type *s, const char *fmt, ...) {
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
void sock_flush(sock_type *s) { tcp_tick(s); }
void sock_noflush(sock_type *s) { (void)s; }
void sock_flushnext(sock_type *s) { (void)s; }

int sock_setbuf(sock_type *s, byte *buf, unsigned len) {
  (void)s;
  (void)buf;
  return (int)len;
}

int sock_rbused(sock_type *s) { return (int)s->rx_len; }
int sock_rbleft(sock_type *s) { return (int)(sizeof(s->rx) - s->rx_len); }
int sock_rbsize(sock_type *s) { return (int)sizeof(s->rx); }

int sock_close(sock_type *s) {
  if (s->lfd >= 0) close(s->lfd);
  if (s->fd >= 0) close(s->fd);
  s->fd = s->lfd = -1;
  s->rx_len = 0;
  s->state = _WATT_CLOSED;
  return 0;
}

int sock_abort(sock_type *s) {
  if (s->fd >= 0 && s->ip_type == tcp_proto) {
    /* A linger time of 0 makes close send a reset. */
    struct linger l = {1, 0};
    setsockopt(s->fd, SOL_SOCKET, SO_LINGER, &l, sizeof(l));
  }
  return sock_close(s);
}

longword sock_his_addr(sock_type *s) { return s->hisaddr; }
word sock_his_port(sock_type *s) { return s->hisport; }

int sock_yield(tcp_Socket *s, void (*fn)(void)) {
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

longword _inet_addr(const char *s) {
  struct in_addr a;
  return inet_aton(s, &a) ? ntohl(a.s_addr) : 0;
}

longword set_timeout(unsigned seconds) {
  /* 0 is "no time-out", thus a time-out is never 0. */
  longword t = sys_now() + (longword)seconds * 1000u;
  return t ? t : 1;
}

int chk_timeout(longword value) { return value && (int32_t)(sys_now() - value) >= 0; }

void ip_timer_init(sock_type *s, unsigned seconds) { s->timeout = seconds ? set_timeout(seconds) : 0; }

int ip_timer_expired(sock_type *s) { return chk_timeout(s->timeout); }

/* The common loop of the sock_wait functions. READY gives 1 when the
 * wait ends without an error. */
static int wait_for(sock_type *s, int seconds, int (*fn)(void), int *statusptr,
                    int (*ready)(sock_type *)) {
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
static int is_up(sock_type *s) {
  return s->state == _WATT_ESTABLISHED || s->state == _WATT_CLOSING || s->state == _WATT_UDP;
}

/* sock_wait_input: data is there. */
static int has_input(sock_type *s) { return sock_dataready(s) > 0; }

/* sock_wait_closed: never ready; the loop ends when the socket closes. */
static int never(sock_type *s) {
  (void)s;
  return 0;
}

int _ip_delay0(sock_type *s, int seconds, int (*fn)(void), int *statusptr) {
  return wait_for(s, seconds, fn, statusptr, is_up);
}

int _ip_delay1(sock_type *s, int seconds, int (*fn)(void), int *statusptr) {
  int r = wait_for(s, seconds, fn, statusptr, has_input);
  /* The peer ended the connection with data that the program can read. */
  if (r && s->rx_len) return 0;
  return r;
}

/* As in WATTCP, the macro jumps to sock_err also when the connection
 * ends (*statusptr 1), which is the result that the program waits for. */
int _ip_delay2(sock_type *s, int seconds, int (*fn)(void), int *statusptr) {
  return wait_for(s, seconds, fn, statusptr, never);
}
