/* poll.c - poll and select for all descriptors: the sockets of the
 * library, and the DOS handles. A file is always ready. The console (a
 * character device as standard input) is ready to read when a key waits.
 *
 * Copyright (C) clang-retro contributors.
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception */
#include "socket-local.h"

#include <errno.h>
#include <poll.h>
#include <string.h>
#include <sys/select.h>
#include <unistd.h>

#include "lwip/tcp.h"

#ifdef __I86__
#include <dos.h>
#else
#include <dpmi.h>
#endif

/* Sets errno and gives -1. */
static int fail(int e) {
  errno = e;
  return -1;
}

/* True when standard input, a device, has a character (INT 21h 0Bh, or
 * INT 21h 4406h for another device). */
static int dos_input_ready(int fd) {
#ifdef __I86__
  union REGS r;
  r.x.ax = 0x4406;
  r.x.bx = (unsigned)fd;
  intdos(&r, &r);
  if (r.x.cflag) return -1;
  return (r.x.ax & 0xff) == 0xff;
#else
  __dpmi_regs r;
  memset(&r, 0, sizeof(r));
  r.x.ax = 0x4406;
  r.x.bx = (unsigned short)fd;
  if (__dpmi_int(0x21, &r) != 0 || (r.x.flags & 1)) return -1;
  return (r.x.ax & 0xff) == 0xff;
#endif
}

/* The events of a socket that are ready, of those asked for. */
static short sock_events(struct dosnet_sock *s, short ask) {
  short ev = 0;
  if (s->family == AF_UNIX) {
    if (__dosnet_unix_readable(s)) ev |= POLLIN;
    if (__dosnet_unix_writable(s)) ev |= POLLOUT;
    if (!s->peer && s->state == SS_CONNECTED) ev |= POLLHUP;
  } else if (s->type == SOCK_STREAM) {
    switch (s->state) {
    case SS_LISTEN:
      if (s->acq_n) ev |= POLLIN;
      break;
    case SS_CONNECTING:
      break;
    case SS_CONNECTED:
      if (s->rx || s->rx_fin || s->shut_rd) ev |= POLLIN;
      if (s->pcb.tcp && tcp_sndbuf(s->pcb.tcp) > 0) ev |= POLLOUT;
      if (s->rx_fin && !s->rx) ev |= POLLHUP;
      break;
    case SS_CLOSED:
      ev |= POLLIN | POLLHUP;
      break;
    default:
      ev |= POLLOUT;
      break;
    }
    if (s->err) ev |= POLLERR;
  } else {
    if (s->dq_n) ev |= POLLIN;
    ev |= POLLOUT;
  }
  /* POLLRDNORM and POLLWRNORM are POLLIN and POLLOUT here. */
  short want = ask;
  if (want & POLLRDNORM) want |= POLLIN;
  if (want & POLLWRNORM) want |= POLLOUT;
  short r = (short)(ev & (want | POLLERR | POLLHUP));
  if ((r & POLLIN) && (ask & POLLRDNORM)) r |= POLLRDNORM;
  if ((r & POLLOUT) && (ask & POLLWRNORM)) r |= POLLWRNORM;
  if (!(ask & POLLIN)) r &= ~POLLIN;
  if (!(ask & POLLOUT)) r &= ~POLLOUT;
  return r;
}

/* The events of one descriptor. */
static short fd_events(int fd, short ask) {
  if (fd < 0) return 0;
  struct dosnet_sock *s = __dosnet_sock(fd);
  if (s) return sock_events(s, ask);
  if (fd >= __MSDOS_FDOPS_BASE) return POLLNVAL;
  if (!isatty(fd)) {
    /* A file is ready; a handle that is not open is not valid. */
    if (lseek(fd, 0, SEEK_CUR) < 0 && errno == EBADF) return POLLNVAL;
    return (short)(ask & (POLLIN | POLLOUT | POLLRDNORM | POLLWRNORM));
  }
  short ev = (short)(ask & (POLLOUT | POLLWRNORM));
  if (ask & (POLLIN | POLLRDNORM)) {
    int r = dos_input_ready(fd);
    if (r < 0) return POLLNVAL;
    if (r) ev |= (short)(ask & (POLLIN | POLLRDNORM));
  }
  return ev;
}

/* Waits until a descriptor is ready or the timeout (ms) ends. */
int poll(struct pollfd fds[], nfds_t n, int timeout) {
  if (!fds && n) return fail(EFAULT);
  uint32_t start = sys_now();
  for (;;) {
    dosnet_poll();
    int ready = 0;
    for (nfds_t i = 0; i < n; i++) {
      fds[i].revents = fd_events(fds[i].fd, fds[i].events);
      if (fds[i].revents) ready++;
    }
    if (ready || timeout == 0) return ready;
    if (timeout > 0 && sys_now() - start >= (uint32_t)timeout) return 0;
    dosnet_idle();
  }
}

/* Waits until a descriptor in the sets is ready or TV ends. */
int select(int n, fd_set *rd, fd_set *wr, fd_set *ex, struct timeval *tv) {
  if (n < 0 || n > FD_SETSIZE) return fail(EINVAL);
  fd_set in_rd, in_wr, in_ex;
  FD_ZERO(&in_rd);
  FD_ZERO(&in_wr);
  FD_ZERO(&in_ex);
  if (rd) in_rd = *rd;
  if (wr) in_wr = *wr;
  if (ex) in_ex = *ex;
  long timeout = -1;
  if (tv) {
    if (tv->tv_sec < 0 || tv->tv_usec < 0) return fail(EINVAL);
    timeout = (long)tv->tv_sec * 1000L + (long)(tv->tv_usec / 1000);
  }
  uint32_t start = sys_now();
  for (;;) {
    dosnet_poll();
    int count = 0;
    fd_set o_rd, o_wr, o_ex;
    FD_ZERO(&o_rd);
    FD_ZERO(&o_wr);
    FD_ZERO(&o_ex);
    for (int fd = 0; fd < n; fd++) {
      short ask = 0;
      if (FD_ISSET(fd, &in_rd)) ask |= POLLIN;
      if (FD_ISSET(fd, &in_wr)) ask |= POLLOUT;
      if (FD_ISSET(fd, &in_ex)) ask |= POLLPRI;
      if (!ask) continue;
      short ev = fd_events(fd, ask);
      if (ev & POLLNVAL) return fail(EBADF);
      /* An error or a hang-up makes a read or a write not block. */
      if ((ask & POLLIN) && (ev & (POLLIN | POLLERR | POLLHUP))) {
        FD_SET(fd, &o_rd);
        count++;
      }
      if ((ask & POLLOUT) && (ev & (POLLOUT | POLLERR))) {
        FD_SET(fd, &o_wr);
        count++;
      }
      if ((ask & POLLPRI) && (ev & POLLPRI)) {
        FD_SET(fd, &o_ex);
        count++;
      }
    }
    if (count || timeout == 0 || (timeout > 0 && sys_now() - start >= (uint32_t)timeout)) {
      if (rd) *rd = o_rd;
      if (wr) *wr = o_wr;
      if (ex) *ex = o_ex;
      if (tv) tv->tv_sec = tv->tv_usec = 0;
      return count;
    }
    dosnet_idle();
  }
}

/* select with a timespec; the signal mask is not used on DOS. */
int pselect(int n, fd_set *rd, fd_set *wr, fd_set *ex, const struct timespec *ts,
            const sigset_t *mask) {
  (void)mask;
  struct timeval tv, *tvp = NULL;
  if (ts) {
    tv.tv_sec = ts->tv_sec;
    tv.tv_usec = (suseconds_t)(ts->tv_nsec / 1000);
    tvp = &tv;
  }
  return select(n, rd, wr, ex, tvp);
}
