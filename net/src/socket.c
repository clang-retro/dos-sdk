/* socket.c - BSD sockets over the raw API of lwIP. A socket is a
 * descriptor of the C library (<sys/fdops.h>), from __MSDOS_FDOPS_BASE
 * up, so read, write, close, fcntl, ioctl and fstat take it. lwIP calls
 * the callbacks of this file from dosnet_poll; a call that waits runs
 * dosnet_poll until its condition is true, the socket is non-blocking, or
 * its time-out passes.
 *
 * TCP data that came in stays in its pbufs until the program reads it;
 * only then does the window open again (tcp_recved). A listening socket
 * keeps the connections that came in, each in a socket of its own that is
 * not yet given to the program, until accept takes them.
 *
 * Copyright (C) clang-retro contributors.
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception */
#include "socket-local.h"

#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <sys/stat.h>

#include "lwip/tcp.h"
#include "lwip/udp.h"

struct dosnet_sock __dosnet_socks[DOSNET_NSOCK];

/* ------------------------------------------------------------------ */
/* Errors */

int __dosnet_errno(err_t err) {
  switch (err) {
  case ERR_OK: return 0;
  case ERR_MEM: return ENOMEM;
  case ERR_BUF: return ENOBUFS;
  case ERR_TIMEOUT: return ETIMEDOUT;
  case ERR_RTE: return EHOSTUNREACH;
  case ERR_INPROGRESS: return EINPROGRESS;
  case ERR_VAL: return EINVAL;
  case ERR_WOULDBLOCK: return EWOULDBLOCK;
  case ERR_USE: return EADDRINUSE;
  case ERR_ALREADY: return EALREADY;
  case ERR_ISCONN: return EISCONN;
  case ERR_CONN: return ENOTCONN;
  case ERR_IF: return ENETDOWN;
  case ERR_ABRT: return ECONNABORTED;
  case ERR_RST: return ECONNRESET;
  case ERR_CLSD: return ENOTCONN;
  case ERR_ARG: return EINVAL;
  default: return EIO;
  }
}

/* Sets errno and gives -1. */
static int fail(int e) {
  errno = e;
  return -1;
}

/* ------------------------------------------------------------------ */
/* The table */

struct dosnet_sock *__dosnet_sock(int fd) {
  unsigned i = (unsigned)(fd - __MSDOS_FDOPS_BASE);
  if (fd < __MSDOS_FDOPS_BASE || i >= DOSNET_NSOCK || !__dosnet_socks[i].used ||
      __dosnet_socks[i].pending)
    return NULL;
  return &__dosnet_socks[i];
}

/* The socket of fd, or NULL with errno EBADF (ENOTSOCK for a DOS
 * handle). */
static struct dosnet_sock *get(int fd) {
  struct dosnet_sock *s = __dosnet_sock(fd);
  if (!s) errno = (fd >= 0 && fd < __MSDOS_FDOPS_BASE) ? ENOTSOCK : EBADF;
  return s;
}

/* Gives a free entry of the socket table, or NULL. */
struct dosnet_sock *__dosnet_alloc_sock(void) {
  for (int i = 0; i < DOSNET_NSOCK; i++) {
    struct dosnet_sock *s = &__dosnet_socks[i];
    if (!s->used) {
      memset(s, 0, sizeof(*s));
      s->used = 1;
      s->fd = __MSDOS_FDOPS_BASE + i;
      return s;
    }
  }
  return NULL;
}

/* Marks an entry of the socket table as free. */
void __dosnet_free_sock(struct dosnet_sock *s) {
  if (s->rx) pbuf_free(s->rx);
  while (s->dq_n) {
    pbuf_free(s->dq[s->dq_head].p);
    s->dq_head = (uint8_t)((s->dq_head + 1) % DOSNET_DGRAMQ);
    s->dq_n--;
  }
  s->used = 0;
}

/* ------------------------------------------------------------------ */
/* Waiting */

int __dosnet_wait(struct dosnet_sock *s, int (*ready)(struct dosnet_sock *), uint32_t timeout_ms) {
  if (ready(s)) return 0;
  /* Let the network run once, also for a non-blocking socket, so that a
   * program that only polls with non-blocking calls moves it on. */
  dosnet_poll();
  if (ready(s)) return 0;
  if (s->nonblock) return EWOULDBLOCK;
  uint32_t start = sys_now();
  for (;;) {
    dosnet_poll();
    if (ready(s)) return 0;
    if (timeout_ms && sys_now() - start >= timeout_ms) return EWOULDBLOCK;
    dosnet_idle();
  }
}

/* ------------------------------------------------------------------ */
/* Addresses */

int __dosnet_from_sockaddr(const struct sockaddr *sa, socklen_t len, ip_addr_t *ip,
                           u16_t *port) {
  if (!sa) return EINVAL;
  if (sa->sa_family == AF_INET) {
    if (len < sizeof(struct sockaddr_in)) return EINVAL;
    const struct sockaddr_in *in = (const struct sockaddr_in *)sa;
    ip_addr_set_ip4_u32(ip, in->sin_addr.s_addr);
    *port = ntohs(in->sin_port);
    return 0;
  }
#if LWIP_IPV6
  if (sa->sa_family == AF_INET6) {
    if (len < sizeof(struct sockaddr_in6)) return EINVAL;
    const struct sockaddr_in6 *in6 = (const struct sockaddr_in6 *)sa;
    if (IN6_IS_ADDR_V4MAPPED(&in6->sin6_addr)) {
      ip_addr_set_ip4_u32(ip, in6->sin6_addr.__u6_addr.__u6_addr32[3]);
    } else {
      IP_ADDR6(ip, in6->sin6_addr.__u6_addr.__u6_addr32[0], in6->sin6_addr.__u6_addr.__u6_addr32[1],
               in6->sin6_addr.__u6_addr.__u6_addr32[2], in6->sin6_addr.__u6_addr.__u6_addr32[3]);
      ip6_addr_set_zone(ip_2_ip6(ip), (u8_t)in6->sin6_scope_id);
    }
    *port = ntohs(in6->sin6_port);
    return 0;
  }
#endif
  return EAFNOSUPPORT;
}

/* Writes an lwIP address and port as a sockaddr; gives its length. */
void __dosnet_to_sockaddr(int family, const ip_addr_t *ip, u16_t port, struct sockaddr *sa,
                          socklen_t *len) {
  struct sockaddr_storage ss;
  socklen_t n;
  memset(&ss, 0, sizeof(ss));
#if LWIP_IPV6
  if (family == AF_INET6) {
    struct sockaddr_in6 *in6 = (struct sockaddr_in6 *)&ss;
    in6->sin6_family = AF_INET6;
    in6->sin6_port = htons(port);
    if (IP_IS_V4(ip)) {
      /* An IPv4 address on an IPv6 socket: ::ffff:a.b.c.d */
      in6->sin6_addr.__u6_addr.__u6_addr16[5] = 0xffff;
      in6->sin6_addr.__u6_addr.__u6_addr32[3] = ip4_addr_get_u32(ip_2_ip4(ip));
    } else {
      memcpy(&in6->sin6_addr, ip_2_ip6(ip)->addr, 16);
      in6->sin6_scope_id = ip6_addr_zone(ip_2_ip6(ip));
    }
    n = sizeof(*in6);
  } else
#endif
  {
    (void)family;
    struct sockaddr_in *in = (struct sockaddr_in *)&ss;
    in->sin_family = AF_INET;
    in->sin_port = htons(port);
    in->sin_addr.s_addr = ip_addr_get_ip4_u32(ip);
    n = sizeof(*in);
  }
  if (sa && len) {
    memcpy(sa, &ss, *len < n ? *len : n);
    *len = n;
  }
}

/* ------------------------------------------------------------------ */
/* TCP callbacks */

/* Data or the end of the data (p NULL) came in. */
static err_t tcp_recv_cb(void *arg, struct tcp_pcb *pcb, struct pbuf *p, err_t err) {
  (void)pcb;
  struct dosnet_sock *s = arg;
  if (!s) {
    if (p) pbuf_free(p);
    return ERR_OK;
  }
  if (!p) {
    s->rx_fin = 1;
    return ERR_OK;
  }
  if (err != ERR_OK) {
    /* The data is not correct: drop it. lwIP keeps a pbuf that the
     * callback refuses, so the callback must take it. */
    pbuf_free(p);
    return ERR_OK;
  }
  if (s->rx)
    pbuf_cat(s->rx, p);
  else
    s->rx = p;
  return ERR_OK;
}

/* lwIP freed the pcb after an error (a reset, an abort or a time-out). */
static void tcp_err_cb(void *arg, err_t err) {
  struct dosnet_sock *s = arg;
  if (!s) return;
  s->pcb.tcp = NULL;
  if (s->state == SS_CONNECTING && (err == ERR_RST || err == ERR_ABRT))
    s->err = ECONNREFUSED;
  else
    s->err = __dosnet_errno(err);
  s->state = SS_CLOSED;
  s->rx_fin = 1;
  if (s->pending && s->listener) {
    /* Not yet accepted: drop it from the queue of its listener. */
    struct dosnet_sock *l = s->listener;
    for (int i = 0; i < l->acq_n; i++) {
      if (l->acq[i] == s) {
        memmove(&l->acq[i], &l->acq[i + 1], (size_t)(l->acq_n - i - 1) * sizeof(l->acq[0]));
        l->acq_n--;
        break;
      }
    }
    __dosnet_free_sock(s);
  }
}

/* A connect finished. */
static err_t tcp_connected_cb(void *arg, struct tcp_pcb *pcb, err_t err) {
  (void)pcb;
  struct dosnet_sock *s = arg;
  if (s) {
    s->state = err == ERR_OK ? SS_CONNECTED : SS_CLOSED;
    if (err != ERR_OK) s->err = __dosnet_errno(err);
  }
  return ERR_OK;
}

/* Sets the callbacks of a TCP pcb to a socket. */
static void tcp_attach(struct dosnet_sock *s, struct tcp_pcb *pcb) {
  s->pcb.tcp = pcb;
  tcp_arg(pcb, s);
  tcp_recv(pcb, tcp_recv_cb);
  tcp_err(pcb, tcp_err_cb);
}

/* A connection came in on a listening socket. */
static err_t tcp_accept_cb(void *arg, struct tcp_pcb *newpcb, err_t err) {
  struct dosnet_sock *l = arg;
  if (err != ERR_OK || !newpcb) return ERR_VAL;
  if (!l || l->acq_n >= l->backlog || l->acq_n >= DOSNET_ACCEPTQ) return ERR_MEM;
  struct dosnet_sock *s = __dosnet_alloc_sock();
  if (!s) return ERR_MEM;
  s->type = SOCK_STREAM;
  s->family = l->family;
  s->state = SS_CONNECTED;
  s->pending = 1;
  s->listener = l;
  s->nodelay = l->nodelay;
  tcp_attach(s, newpcb);
  if (s->nodelay) tcp_nagle_disable(newpcb);
  l->acq[l->acq_n++] = s;
  return ERR_OK;
}

/* ------------------------------------------------------------------ */
/* UDP callback */

/* A datagram came in. The queue keeps up to DOSNET_DGRAMQ of them. */
static void udp_recv_cb(void *arg, struct udp_pcb *pcb, struct pbuf *p, const ip_addr_t *addr,
                        u16_t port) {
  (void)pcb;
  struct dosnet_sock *s = arg;
  if (!s || s->shut_rd || s->dq_n >= DOSNET_DGRAMQ) {
    pbuf_free(p);
    return;
  }
  int i = (s->dq_head + s->dq_n) % DOSNET_DGRAMQ;
  s->dq[i].p = p;
  ip_addr_copy(s->dq[i].addr, *addr);
  s->dq[i].port = port;
  s->dq_n++;
}

/* ------------------------------------------------------------------ */
/* Making and closing */

/* The lwIP address type of a socket family. */
static u8_t ip_type(int family) {
#if LWIP_IPV6
  return family == AF_INET6 ? IPADDR_TYPE_ANY : IPADDR_TYPE_V4;
#else
  (void)family;
  return IPADDR_TYPE_V4;
#endif
}

/* Makes a TCP, UDP or AF_UNIX socket; gives its descriptor, or -1. */
int socket(int domain, int type, int protocol) {
  __dosnet_ensure();
  __dosnet_install_fdops();
  if (domain == AF_UNIX) return __dosnet_unix_socket(type, protocol);
  if (domain != AF_INET
#if LWIP_IPV6
      && domain != AF_INET6
#endif
  )
    return fail(EAFNOSUPPORT);
  if (type == SOCK_STREAM) {
    if (protocol != 0 && protocol != IPPROTO_TCP) return fail(EPROTONOSUPPORT);
  } else if (type == SOCK_DGRAM) {
    if (protocol != 0 && protocol != IPPROTO_UDP) return fail(EPROTONOSUPPORT);
  } else {
    return fail(EPROTOTYPE);
  }
  struct dosnet_sock *s = __dosnet_alloc_sock();
  if (!s) return fail(EMFILE);
  s->type = (uint8_t)type;
  s->family = (uint8_t)domain;
  if (type == SOCK_STREAM) {
    struct tcp_pcb *pcb = tcp_new_ip_type(ip_type(domain));
    if (!pcb) {
      __dosnet_free_sock(s);
      return fail(ENOBUFS);
    }
    tcp_attach(s, pcb);
  } else {
    struct udp_pcb *pcb = udp_new_ip_type(ip_type(domain));
    if (!pcb) {
      __dosnet_free_sock(s);
      return fail(ENOBUFS);
    }
    s->pcb.udp = pcb;
    udp_recv(pcb, udp_recv_cb, s);
  }
  return s->fd;
}

/* Closes a TCP pcb: gracefully, or with a reset for SO_LINGER 0. */
static void tcp_drop(struct dosnet_sock *s) {
  struct tcp_pcb *pcb = s->pcb.tcp;
  if (!pcb) return;
  s->pcb.tcp = NULL;
  tcp_arg(pcb, NULL);
  if (pcb->state == LISTEN) {
    tcp_accept(pcb, NULL);
    tcp_close(pcb);
    return;
  }
  tcp_recv(pcb, NULL);
  tcp_err(pcb, NULL);
  tcp_sent(pcb, NULL);
  if (s->rx) {
    /* Data that was not read: tell the other end with a reset. */
    tcp_abort(pcb);
    return;
  }
  if (s->linger_on && s->linger_sec == 0) {
    tcp_abort(pcb);
    return;
  }
  if (tcp_close(pcb) != ERR_OK) tcp_abort(pcb);
}

/* Closes a socket and frees its pcb and its buffers. */
int __dosnet_close(int fd) {
  struct dosnet_sock *s = get(fd);
  if (!s) return -1;
  if (s->type == SOCK_STREAM && s->family == AF_UNIX) {
    __dosnet_unix_close(s);
  } else if (s->type == SOCK_STREAM) {
    /* The connections that no accept took. */
    while (s->acq_n) {
      struct dosnet_sock *c = s->acq[--s->acq_n];
      c->pending = 0;
      if (c->pcb.tcp) {
        tcp_arg(c->pcb.tcp, NULL);
        tcp_abort(c->pcb.tcp);
      }
      __dosnet_free_sock(c);
    }
    tcp_drop(s);
  } else if (s->pcb.udp) {
    udp_remove(s->pcb.udp);
  }
  __dosnet_free_sock(s);
  return 0;
}

/* ------------------------------------------------------------------ */
/* Addresses of a socket */

int bind(int fd, const struct sockaddr *addr, socklen_t len) {
  struct dosnet_sock *s = get(fd);
  if (!s) return -1;
  if (s->family == AF_UNIX) return fail(EOPNOTSUPP);
  ip_addr_t ip;
  u16_t port;
  int e = __dosnet_from_sockaddr(addr, len, &ip, &port);
  if (e) return fail(e);
#if LWIP_IPV6
  /* An IPv6 socket bound to :: takes IPv4 connections too. */
  if (s->family == AF_INET6 && ip_addr_isany(&ip)) ip = *IP_ANY_TYPE;
#endif
  err_t err;
  if (s->type == SOCK_STREAM) {
    if (!s->pcb.tcp) return fail(EINVAL);
    if (s->reuse) ip_set_option(s->pcb.tcp, SOF_REUSEADDR);
    err = tcp_bind(s->pcb.tcp, &ip, port);
  } else {
    if (s->reuse) ip_set_option(s->pcb.udp, SOF_REUSEADDR);
    err = udp_bind(s->pcb.udp, &ip, port);
  }
  if (err != ERR_OK) return fail(err == ERR_USE ? EADDRINUSE : __dosnet_errno(err));
  s->bound = 1;
  return 0;
}

/* The local address and port of a socket's pcb. */
static int local_of(struct dosnet_sock *s, ip_addr_t *ip, u16_t *port) {
  if (s->type == SOCK_STREAM) {
    if (!s->pcb.tcp) return EINVAL;
    *ip = s->pcb.tcp->local_ip;
    *port = s->pcb.tcp->local_port;
  } else {
    *ip = s->pcb.udp->local_ip;
    *port = s->pcb.udp->local_port;
  }
  return 0;
}

/* Gives the local address of a socket. */
int getsockname(int fd, struct sockaddr *addr, socklen_t *len) {
  struct dosnet_sock *s = get(fd);
  if (!s) return -1;
  if (!addr || !len) return fail(EFAULT);
  if (s->family == AF_UNIX) return __dosnet_unix_name(s, addr, len);
  ip_addr_t ip;
  u16_t port;
  int e = local_of(s, &ip, &port);
  if (e) return fail(e);
  __dosnet_to_sockaddr(s->family, &ip, port, addr, len);
  return 0;
}

/* Gives the address of the peer of a connected socket. */
int getpeername(int fd, struct sockaddr *addr, socklen_t *len) {
  struct dosnet_sock *s = get(fd);
  if (!s) return -1;
  if (!addr || !len) return fail(EFAULT);
  if (s->family == AF_UNIX) {
    if (!s->peer) return fail(ENOTCONN);
    return __dosnet_unix_name(s, addr, len);
  }
  if (s->type == SOCK_STREAM) {
    if (!s->pcb.tcp || s->state != SS_CONNECTED) return fail(ENOTCONN);
    __dosnet_to_sockaddr(s->family, &s->pcb.tcp->remote_ip, s->pcb.tcp->remote_port, addr, len);
  } else {
    if (!(s->pcb.udp->flags & UDP_FLAGS_CONNECTED)) return fail(ENOTCONN);
    __dosnet_to_sockaddr(s->family, &s->pcb.udp->remote_ip, s->pcb.udp->remote_port, addr, len);
  }
  return 0;
}

/* ------------------------------------------------------------------ */
/* Connections */

/* True when a connect has finished, well or not. */
static int connect_done(struct dosnet_sock *s) { return s->state != SS_CONNECTING; }

/* Connects a socket to an address; waits unless it is non-blocking. */
int connect(int fd, const struct sockaddr *addr, socklen_t len) {
  struct dosnet_sock *s = get(fd);
  if (!s) return -1;
  if (s->family == AF_UNIX) return fail(EOPNOTSUPP);
  ip_addr_t ip;
  u16_t port;
  if (s->type == SOCK_DGRAM) {
    if (addr && addr->sa_family == AF_UNSPEC) {
      udp_disconnect(s->pcb.udp);
      return 0;
    }
    int e = __dosnet_from_sockaddr(addr, len, &ip, &port);
    if (e) return fail(e);
    err_t err = udp_connect(s->pcb.udp, &ip, port);
    return err == ERR_OK ? 0 : fail(__dosnet_errno(err));
  }
  if (s->state == SS_CONNECTING) return fail(EALREADY);
  if (s->state == SS_CONNECTED) return fail(EISCONN);
  if (s->state == SS_LISTEN || !s->pcb.tcp) return fail(EINVAL);
  int e = __dosnet_from_sockaddr(addr, len, &ip, &port);
  if (e) return fail(e);
  if (port == 0) return fail(EADDRNOTAVAIL);
  s->state = SS_CONNECTING;
  s->err = 0;
  err_t err = tcp_connect(s->pcb.tcp, &ip, port, tcp_connected_cb);
  if (err != ERR_OK) {
    s->state = SS_NONE;
    return fail(__dosnet_errno(err));
  }
  if (s->nonblock) return fail(EINPROGRESS);
  __dosnet_wait(s, connect_done, 0);
  if (s->state != SS_CONNECTED) {
    int ce = s->err ? s->err : ECONNREFUSED;
    s->err = 0;
    return fail(ce);
  }
  return 0;
}

/* Makes a TCP socket accept connections. */
int listen(int fd, int backlog) {
  struct dosnet_sock *s = get(fd);
  if (!s) return -1;
  if (s->type != SOCK_STREAM || s->family == AF_UNIX) return fail(EOPNOTSUPP);
  if (backlog < 1) backlog = 1;
  if (backlog > DOSNET_ACCEPTQ) backlog = DOSNET_ACCEPTQ;
  s->backlog = (uint8_t)backlog;
  if (s->state == SS_LISTEN) return 0;
  if (!s->pcb.tcp || s->state != SS_NONE) return fail(EINVAL);
  if (!s->bound) {
    /* Bind to any address and a free port, as BSD does. */
    if (tcp_bind(s->pcb.tcp, IP_ANY_TYPE, 0) != ERR_OK) return fail(EADDRINUSE);
    s->bound = 1;
  }
  err_t err;
  struct tcp_pcb *lpcb = tcp_listen_with_backlog_and_err(s->pcb.tcp, (u8_t)backlog, &err);
  if (!lpcb) return fail(__dosnet_errno(err));
  s->pcb.tcp = lpcb;
  tcp_arg(lpcb, s);
  tcp_accept(lpcb, tcp_accept_cb);
  s->state = SS_LISTEN;
  return 0;
}

/* True when a connection waits, or the socket has an error. */
static int accept_ready(struct dosnet_sock *s) { return s->acq_n > 0 || !s->pcb.tcp; }

/* Gives the next connection of a listening socket. */
int accept(int fd, struct sockaddr *addr, socklen_t *len) {
  struct dosnet_sock *s = get(fd);
  if (!s) return -1;
  if (s->family == AF_UNIX) return fail(EOPNOTSUPP);
  if (s->type != SOCK_STREAM) return fail(EOPNOTSUPP);
  if (s->state != SS_LISTEN) return fail(EINVAL);
  int e = __dosnet_wait(s, accept_ready, s->rcvtimeo);
  if (e) return fail(e);
  if (!s->acq_n) return fail(ECONNABORTED);
  struct dosnet_sock *c = s->acq[0];
  memmove(&s->acq[0], &s->acq[1], (size_t)(--s->acq_n) * sizeof(s->acq[0]));
  c->pending = 0;
  c->listener = NULL;
  /* Let lwIP take the next connection into the backlog. */
  tcp_backlog_accepted(c->pcb.tcp);
  if (addr && len) {
    if (c->pcb.tcp)
      __dosnet_to_sockaddr(c->family, &c->pcb.tcp->remote_ip, c->pcb.tcp->remote_port, addr, len);
    else
      *len = 0;
  }
  return c->fd;
}

/* Stops reception, transmission or both on a socket. */
int shutdown(int fd, int how) {
  struct dosnet_sock *s = get(fd);
  if (!s) return -1;
  if (how < SHUT_RD || how > SHUT_RDWR) return fail(EINVAL);
  int rd = how != SHUT_WR, wr = how != SHUT_RD;
  if (rd) s->shut_rd = 1;
  if (wr) s->shut_wr = 1;
  if (s->family == AF_UNIX) return __dosnet_unix_shutdown(s);
  if (s->type == SOCK_STREAM) {
    if (s->state != SS_CONNECTED || !s->pcb.tcp) return fail(ENOTCONN);
    err_t err = tcp_shutdown(s->pcb.tcp, 0, wr);
    if (err != ERR_OK) return fail(__dosnet_errno(err));
  }
  return 0;
}

/* ------------------------------------------------------------------ */
/* Data */

/* True when a TCP socket has data, the end of the data, or an error. */
static int tcp_readable(struct dosnet_sock *s) {
  return s->rx || s->rx_fin || s->err || !s->pcb.tcp || s->shut_rd;
}

/* True when a TCP socket has room in its send buffer, or an error. */
static int tcp_writable(struct dosnet_sock *s) {
  return !s->pcb.tcp || s->err || (tcp_sndbuf(s->pcb.tcp) > 0 && tcp_sndqueuelen(s->pcb.tcp) < TCP_SND_QUEUELEN);
}

/* True when a UDP socket has a datagram. */
static int udp_readable(struct dosnet_sock *s) { return s->dq_n > 0 || s->shut_rd; }

/* Copies up to len bytes of TCP data to buf; takes them unless peek. */
static size_t tcp_take(struct dosnet_sock *s, uint8_t *buf, size_t len, int peek) {
  size_t got = 0;
  while (s->rx && got < len) {
    size_t n = len - got;
    /* A peek reads from offset got of the chain; a read takes from 0. */
    size_t avail = peek ? s->rx->tot_len - got : s->rx->tot_len;
    if (n > avail) n = avail;
    if (n > 0xfff0) n = 0xfff0;
    pbuf_copy_partial(s->rx, buf + got, (u16_t)n, peek ? (u16_t)got : 0);
    got += n;
    if (peek) {
      if (got >= s->rx->tot_len) break;
      continue;
    }
    s->rx = pbuf_free_header(s->rx, (u16_t)n);
    if (s->pcb.tcp) tcp_recved(s->pcb.tcp, (u16_t)n);
  }
  return got;
}

/* Receives data and the address of the sender. */
ssize_t recvfrom(int fd, void *buf, size_t len, int flags, struct sockaddr *from,
                 socklen_t *fromlen) {
  struct dosnet_sock *s = get(fd);
  if (!s) return -1;
  int peek = (flags & MSG_PEEK) != 0;
  int dontwait = (flags & MSG_DONTWAIT) != 0;
  uint8_t nb = s->nonblock;
  if (dontwait) s->nonblock = 1;
  ssize_t result;
  if (s->family == AF_UNIX) {
    result = __dosnet_unix_recv(s, buf, len, flags);
  } else if (s->type == SOCK_STREAM) {
    if (s->state == SS_LISTEN || (s->state != SS_CONNECTED && s->state != SS_CLOSED)) {
      s->nonblock = nb;
      return fail(ENOTCONN);
    }
    size_t got = 0;
    for (;;) {
      int e = __dosnet_wait(s, tcp_readable, s->rcvtimeo);
      if (e) {
        if (got) break;
        s->nonblock = nb;
        return fail(e);
      }
      if (!s->rx) {
        if (s->err && !got) {
          int err = s->err;
          s->err = 0;
          s->nonblock = nb;
          if (err == ENOTCONN) return 0;
          return fail(err);
        }
        break; /* the end of the data */
      }
      got += tcp_take(s, (uint8_t *)buf + got, len - got, peek);
      if (got == len || !(flags & MSG_WAITALL) || peek) break;
    }
    if (from && fromlen && s->pcb.tcp)
      __dosnet_to_sockaddr(s->family, &s->pcb.tcp->remote_ip, s->pcb.tcp->remote_port, from,
                           fromlen);
    result = (ssize_t)got;
  } else {
    int e = __dosnet_wait(s, udp_readable, s->rcvtimeo);
    if (e) {
      s->nonblock = nb;
      return fail(e);
    }
    if (!s->dq_n) {
      s->nonblock = nb;
      return 0;
    }
    struct dosnet_dgram *d = &s->dq[s->dq_head];
    size_t n = d->p->tot_len < len ? d->p->tot_len : len;
    pbuf_copy_partial(d->p, buf, (u16_t)n, 0);
    if (from && fromlen) __dosnet_to_sockaddr(s->family, &d->addr, d->port, from, fromlen);
    if (!peek) {
      pbuf_free(d->p);
      s->dq_head = (uint8_t)((s->dq_head + 1) % DOSNET_DGRAMQ);
      s->dq_n--;
    }
    result = (ssize_t)n;
  }
  s->nonblock = nb;
  return result;
}

/* Receives data from a connected socket. */
ssize_t recv(int fd, void *buf, size_t len, int flags) {
  return recvfrom(fd, buf, len, flags, NULL, NULL);
}

/* Sends a UDP datagram to ip:port, or to the connected address when ip
 * is NULL. */
static ssize_t udp_out(struct dosnet_sock *s, const void *buf, size_t len, const ip_addr_t *ip,
                       u16_t port) {
  if (len > 0xffff - 8) return fail(EMSGSIZE);
  struct pbuf *p = pbuf_alloc(PBUF_TRANSPORT, (u16_t)len, PBUF_RAM);
  if (!p) return fail(ENOBUFS);
  pbuf_take(p, buf, (u16_t)len);
  err_t err;
  if (ip) {
    if (ip_addr_isbroadcast(ip, netif_default) && !s->broadcast) {
      pbuf_free(p);
      return fail(EACCES);
    }
    err = udp_sendto(s->pcb.udp, p, ip, port);
  } else {
    err = udp_send(s->pcb.udp, p);
  }
  pbuf_free(p);
  if (err != ERR_OK) return fail(__dosnet_errno(err));
  dosnet_poll();
  return (ssize_t)len;
}

/* Sends data to an address, or on a connected socket. */
ssize_t sendto(int fd, const void *buf, size_t len, int flags, const struct sockaddr *to,
               socklen_t tolen) {
  struct dosnet_sock *s = get(fd);
  if (!s) return -1;
  if (s->shut_wr) return fail(EPIPE);
  if (s->family == AF_UNIX) return __dosnet_unix_send(s, buf, len, flags);
  if (s->type == SOCK_DGRAM) {
    if (!to) {
      if (!(s->pcb.udp->flags & UDP_FLAGS_CONNECTED)) return fail(EDESTADDRREQ);
      return udp_out(s, buf, len, NULL, 0);
    }
    ip_addr_t ip;
    u16_t port;
    int e = __dosnet_from_sockaddr(to, tolen, &ip, &port);
    if (e) return fail(e);
    return udp_out(s, buf, len, &ip, port);
  }
  if (s->state != SS_CONNECTED) return fail(s->state == SS_CLOSED && s->err ? s->err : ENOTCONN);
  uint8_t nb = s->nonblock;
  if (flags & MSG_DONTWAIT) s->nonblock = 1;
  const uint8_t *p = buf;
  size_t sent = 0;
  while (sent < len) {
    int e = __dosnet_wait(s, tcp_writable, s->sndtimeo);
    if (e || !s->pcb.tcp || s->err) {
      s->nonblock = nb;
      if (sent) return (ssize_t)sent;
      if (!e) {
        e = s->err ? s->err : EPIPE;
        s->err = 0;
      }
      return fail(e);
    }
    size_t n = tcp_sndbuf(s->pcb.tcp);
    if (n > len - sent) n = len - sent;
    if (n > 0xffff) n = 0xffff;
    u8_t wflags = TCP_WRITE_FLAG_COPY;
    if (sent + n < len) wflags |= TCP_WRITE_FLAG_MORE;
    err_t err = tcp_write(s->pcb.tcp, p + sent, (u16_t)n, wflags);
    if (err == ERR_MEM) {
      /* The queue is full: send what is there and wait. */
      tcp_output(s->pcb.tcp);
      dosnet_poll();
      if (s->nonblock) {
        s->nonblock = nb;
        if (sent) return (ssize_t)sent;
        return fail(EWOULDBLOCK);
      }
      dosnet_idle();
      continue;
    }
    if (err != ERR_OK) {
      s->nonblock = nb;
      return sent ? (ssize_t)sent : fail(__dosnet_errno(err));
    }
    sent += n;
    if (s->nonblock) break;
  }
  if (s->pcb.tcp) tcp_output(s->pcb.tcp);
  dosnet_poll();
  s->nonblock = nb;
  return (ssize_t)sent;
}

/* Sends data on a connected socket. */
ssize_t send(int fd, const void *buf, size_t len, int flags) {
  return sendto(fd, buf, len, flags, NULL, 0);
}

/* Sends the data of an iovec list. */
ssize_t sendmsg(int fd, const struct msghdr *msg, int flags) {
  if (!msg || msg->msg_iovlen < 0) return fail(EINVAL);
  /* Gather into one buffer, so that a datagram stays one datagram. */
  size_t total = 0;
  for (int i = 0; i < msg->msg_iovlen; i++) total += msg->msg_iov[i].iov_len;
  uint8_t *tmp = malloc(total ? total : 1);
  if (!tmp) return fail(ENOBUFS);
  size_t off = 0;
  for (int i = 0; i < msg->msg_iovlen; i++) {
    memcpy(tmp + off, msg->msg_iov[i].iov_base, msg->msg_iov[i].iov_len);
    off += msg->msg_iov[i].iov_len;
  }
  ssize_t r = sendto(fd, tmp, total, flags, msg->msg_name, msg->msg_namelen);
  free(tmp);
  return r;
}

/* Receives data into an iovec list. */
ssize_t recvmsg(int fd, struct msghdr *msg, int flags) {
  if (!msg || msg->msg_iovlen < 0) return fail(EINVAL);
  size_t total = 0;
  for (int i = 0; i < msg->msg_iovlen; i++) total += msg->msg_iov[i].iov_len;
  uint8_t *tmp = malloc(total ? total : 1);
  if (!tmp) return fail(ENOBUFS);
  socklen_t namelen = msg->msg_namelen;
  ssize_t r = recvfrom(fd, tmp, total, flags, msg->msg_name, msg->msg_name ? &namelen : NULL);
  if (r >= 0) {
    size_t off = 0;
    for (int i = 0; i < msg->msg_iovlen && off < (size_t)r; i++) {
      size_t n = msg->msg_iov[i].iov_len;
      if (n > (size_t)r - off) n = (size_t)r - off;
      memcpy(msg->msg_iov[i].iov_base, tmp + off, n);
      off += n;
    }
    msg->msg_namelen = namelen;
    msg->msg_controllen = 0;
    msg->msg_flags = 0;
  }
  free(tmp);
  return r;
}

/* Gives 1 at the urgent mark; lwIP has no urgent data, thus 0. */
int sockatmark(int fd) {
  struct dosnet_sock *s = get(fd);
  if (!s) return -1;
  /* lwIP gives urgent data in line, so the mark is never ahead. */
  return 0;
}

/* ------------------------------------------------------------------ */
/* The descriptor functions of the C library */

/* read: recv without flags. */
static ssize_t fd_read(int fd, void *buf, size_t count) { return recv(fd, buf, count, 0); }

/* write: send without flags. */
static ssize_t fd_write(int fd, const void *buf, size_t count) {
  return send(fd, buf, count, 0);
}

/* fcntl: O_NONBLOCK in F_GETFL and F_SETFL. */
static int fd_fcntl(int fd, int cmd, long arg) {
  struct dosnet_sock *s = get(fd);
  if (!s) return -1;
  switch (cmd) {
  case F_GETFL: return O_RDWR | (s->nonblock ? O_NONBLOCK : 0);
  case F_SETFL: s->nonblock = (arg & O_NONBLOCK) != 0; return 0;
  case F_GETFD:
  case F_SETFD: return 0;
  default: return fail(EINVAL);
  }
}

/* ioctl: FIONBIO, FIONREAD and SIOCATMARK. */
static int fd_ioctl(int fd, unsigned long req, void *arg) {
  struct dosnet_sock *s = get(fd);
  if (!s) return -1;
  switch ((uint16_t)req) {
  case (uint16_t)FIONBIO: s->nonblock = *(int *)arg != 0; return 0;
  case (uint16_t)FIONREAD: {
    dosnet_poll();
    unsigned long n = 0;
    if (s->family == AF_UNIX)
      n = __dosnet_unix_pending(s);
    else if (s->type == SOCK_STREAM)
      n = s->rx ? (unsigned long)s->rx->tot_len : 0;
    else if (s->dq_n)
      n = s->dq[s->dq_head].p->tot_len;
    *(int *)arg = (int)n;
    return 0;
  }
  case (uint16_t)SIOCATMARK: *(int *)arg = 0; return 0;
  default: return fail(ENOTTY);
  }
}

/* fstat: a socket. */
static int fd_fstat(int fd, struct stat *st) {
  if (!get(fd)) return -1;
  memset(st, 0, sizeof(*st));
  st->st_mode = S_IFSOCK | 0666;
  st->st_nlink = 1;
  st->st_blksize = TCP_MSS;
  return 0;
}

static const struct __msdos_fdops sock_fdops = {fd_read,  fd_write, __dosnet_close,
                                                fd_fcntl, fd_ioctl, fd_fstat};

void __dosnet_install_fdops(void) { __msdos_fdops = &sock_fdops; }
