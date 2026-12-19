/* unix.c - AF_UNIX stream sockets in the program: socketpair. Each end
 * has a buffer of DOSNET_UNIX_BUF bytes for the data that comes to it.
 * DOS has one program at a time, so there are no named AF_UNIX sockets:
 * bind, connect and listen fail with EOPNOTSUPP.
 *
 * Copyright (C) clang-retro contributors.
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception */
#include "socket-local.h"

#include <errno.h>
#include <string.h>
#include <sys/un.h>

/* Sets errno and gives -1. */
static int fail(int e) {
  errno = e;
  return -1;
}

/* Makes one end. */
static struct dosnet_sock *new_end(void) {
  struct dosnet_sock *s = __dosnet_alloc_sock();
  if (!s) return NULL;
  s->ubuf = malloc(DOSNET_UNIX_BUF);
  if (!s->ubuf) {
    __dosnet_free_sock(s);
    return NULL;
  }
  s->type = SOCK_STREAM;
  s->family = AF_UNIX;
  s->state = SS_NONE;
  return s;
}

/* Makes an AF_UNIX stream socket. */
int __dosnet_unix_socket(int type, int protocol) {
  if (type != SOCK_STREAM) return fail(EPROTOTYPE);
  if (protocol != 0) return fail(EPROTONOSUPPORT);
  struct dosnet_sock *s = new_end();
  return s ? s->fd : fail(ENFILE);
}

/* Makes two connected AF_UNIX sockets. */
int socketpair(int domain, int type, int protocol, int sv[2]) {
  __dosnet_install_fdops();
  if (domain != AF_UNIX) return fail(EOPNOTSUPP);
  if (type != SOCK_STREAM) return fail(EPROTOTYPE);
  if (protocol != 0) return fail(EPROTONOSUPPORT);
  struct dosnet_sock *a = new_end();
  if (!a) return fail(ENFILE);
  struct dosnet_sock *b = new_end();
  if (!b) {
    free(a->ubuf);
    __dosnet_free_sock(a);
    return fail(ENFILE);
  }
  a->peer = b;
  b->peer = a;
  a->state = b->state = SS_CONNECTED;
  sv[0] = a->fd;
  sv[1] = b->fd;
  return 0;
}

/* Closes an AF_UNIX socket and tells its peer. */
void __dosnet_unix_close(struct dosnet_sock *s) {
  if (s->peer) {
    s->peer->peer = NULL;
    s->peer->rx_fin = 1;
  }
  free(s->ubuf);
  s->ubuf = NULL;
}

/* Writes the sockaddr_un of an AF_UNIX socket. */
int __dosnet_unix_name(struct dosnet_sock *s, struct sockaddr *addr, socklen_t *len) {
  (void)s;
  struct sockaddr_un un;
  memset(&un, 0, sizeof(un));
  un.sun_family = AF_UNIX;
  socklen_t n = (socklen_t)sizeof(un.sun_family);
  memcpy(addr, &un, *len < n ? *len : n);
  *len = n;
  return 0;
}

/* Stops reception or transmission on an AF_UNIX socket. */
int __dosnet_unix_shutdown(struct dosnet_sock *s) {
  if (s->shut_wr && s->peer) s->peer->rx_fin = 1;
  return 0;
}

/* True when an AF_UNIX socket has data or an end of data. */
int __dosnet_unix_readable(struct dosnet_sock *s) {
  return s->ulen > 0 || s->rx_fin || !s->peer || s->shut_rd;
}

/* True when the ring of the peer has free space. */
int __dosnet_unix_writable(struct dosnet_sock *s) {
  return !s->peer || s->peer->ulen < DOSNET_UNIX_BUF;
}

unsigned long __dosnet_unix_pending(struct dosnet_sock *s) { return s->ulen; }

/* Reads from the ring of an AF_UNIX socket. */
ssize_t __dosnet_unix_recv(struct dosnet_sock *s, void *buf, size_t len, int flags) {
  size_t got = 0;
  uint8_t *out = buf;
  for (;;) {
    int e = __dosnet_wait(s, __dosnet_unix_readable, s->rcvtimeo);
    if (e) {
      if (got) break;
      return fail(e);
    }
    if (!s->ulen) break; /* the other end closed or shut down */
    unsigned head = s->uhead, n = s->ulen;
    while (n && got < len) {
      out[got++] = s->ubuf[head];
      head = (head + 1) % DOSNET_UNIX_BUF;
      n--;
    }
    if (!(flags & MSG_PEEK)) {
      s->uhead = head;
      s->ulen = n;
    }
    if (got == len || !(flags & MSG_WAITALL) || (flags & MSG_PEEK)) break;
  }
  return (ssize_t)got;
}

/* Writes to the ring of the peer of an AF_UNIX socket. */
ssize_t __dosnet_unix_send(struct dosnet_sock *s, const void *buf, size_t len, int flags) {
  (void)flags;
  const uint8_t *in = buf;
  size_t sent = 0;
  while (sent < len) {
    if (!s->peer) return sent ? (ssize_t)sent : fail(EPIPE);
    int e = __dosnet_wait(s, __dosnet_unix_writable, s->sndtimeo);
    if (e) return sent ? (ssize_t)sent : fail(e);
    struct dosnet_sock *p = s->peer;
    if (!p) continue;
    while (sent < len && p->ulen < DOSNET_UNIX_BUF) {
      p->ubuf[(p->uhead + p->ulen) % DOSNET_UNIX_BUF] = in[sent++];
      p->ulen++;
    }
    if (s->nonblock) break;
  }
  return (ssize_t)sent;
}
