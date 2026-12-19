/* socket-local.h - the socket table of the DOS network library, which
 * socket.c, unix.c, poll.c and the WATTCP layer share.
 *
 * Copyright (C) clang-retro contributors.
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception */
#ifndef DOSNET_SOCKET_LOCAL_H
#define DOSNET_SOCKET_LOCAL_H

#include "dosnet-local.h"

#include <netinet/in.h>
#include <sys/fdops.h>
#include <sys/socket.h>

#include "lwip/err.h"
#include "lwip/sys.h"
#include "lwip/timeouts.h"

/* The sockets a program can have: descriptors __MSDOS_FDOPS_BASE to
 * __MSDOS_FDOPS_BASE + DOSNET_NSOCK - 1. */
#if DOSNET_SMALL
#define DOSNET_NSOCK 16
#else
#define DOSNET_NSOCK 64
#endif
#define DOSNET_ACCEPTQ 8
#define DOSNET_DGRAMQ 8
#define DOSNET_UNIX_BUF 4096

enum { SS_NONE, SS_CONNECTING, SS_CONNECTED, SS_LISTEN, SS_CLOSED };

struct dosnet_dgram {
  struct pbuf *p;
  ip_addr_t addr;
  u16_t port;
};

struct dosnet_sock {
  uint8_t used;
  uint8_t pending; /* a connection that accept has not taken */
  uint8_t type;    /* SOCK_STREAM or SOCK_DGRAM */
  uint8_t family;  /* AF_INET, AF_INET6 or AF_UNIX */
  uint8_t state;   /* SS_ */
  uint8_t nonblock, bound, reuse, broadcast, nodelay, keepalive, oobinline;
  uint8_t shut_rd, shut_wr, rx_fin, linger_on;
  int fd;
  int err; /* the error of SO_ERROR, an errno value */
  int linger_sec;
  uint32_t rcvtimeo, sndtimeo; /* milliseconds, 0 for none */
  union {
    struct tcp_pcb *tcp;
    struct udp_pcb *udp;
  } pcb;
  /* TCP: the data that came in. */
  struct pbuf *rx;
  /* TCP listening: the connections that came in. */
  struct dosnet_sock *acq[DOSNET_ACCEPTQ];
  uint8_t acq_n, backlog;
  struct dosnet_sock *listener; /* of a pending connection */
  /* UDP: the datagrams that came in. */
  struct dosnet_dgram dq[DOSNET_DGRAMQ];
  uint8_t dq_head, dq_n;
  /* AF_UNIX: the other end and the bytes that came in. */
  struct dosnet_sock *peer;
  uint8_t *ubuf;
  unsigned uhead, ulen;
};

extern struct dosnet_sock __dosnet_socks[DOSNET_NSOCK];

/* The socket of a descriptor, or NULL. */
struct dosnet_sock *__dosnet_sock(int fd);

/* The errno value of an lwIP error. */
int __dosnet_errno(err_t err);

/* Runs the network until ready(s), for at most timeout_ms (0: no
 * limit). Gives 0, or EWOULDBLOCK for a non-blocking socket or at the
 * time-out. */
int __dosnet_wait(struct dosnet_sock *s, int (*ready)(struct dosnet_sock *), uint32_t timeout_ms);

/* Address conversions. __dosnet_from_sockaddr gives 0 or an errno. */
int __dosnet_from_sockaddr(const struct sockaddr *sa, socklen_t len, ip_addr_t *ip, u16_t *port);
/* Writes an lwIP address and port as a sockaddr; gives its length. */
void __dosnet_to_sockaddr(int family, const ip_addr_t *ip, u16_t port, struct sockaddr *sa,
                          socklen_t *len);

/* Sets __msdos_fdops to the functions of the sockets. */
void __dosnet_install_fdops(void);

/* Closes a socket descriptor. */
int __dosnet_close(int fd);

/* unix.c: AF_UNIX stream sockets in the program (socketpair). */
int __dosnet_unix_socket(int type, int protocol);
void __dosnet_unix_close(struct dosnet_sock *s);
int __dosnet_unix_name(struct dosnet_sock *s, struct sockaddr *addr, socklen_t *len);
int __dosnet_unix_shutdown(struct dosnet_sock *s);
ssize_t __dosnet_unix_recv(struct dosnet_sock *s, void *buf, size_t len, int flags);
ssize_t __dosnet_unix_send(struct dosnet_sock *s, const void *buf, size_t len, int flags);
unsigned long __dosnet_unix_pending(struct dosnet_sock *s);
int __dosnet_unix_readable(struct dosnet_sock *s);
int __dosnet_unix_writable(struct dosnet_sock *s);

/* A free socket slot, cleared and marked used, or NULL. */
struct dosnet_sock *__dosnet_alloc_sock(void);
/* Frees the slot and the data of a socket. */
void __dosnet_free_sock(struct dosnet_sock *s);

#endif
