/* sockopt.c - getsockopt and setsockopt.
 *
 * Copyright (C) clang-retro contributors.
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception */
#include "socket-local.h"

#include <errno.h>
#include <netinet/tcp.h>
#include <string.h>
#include <sys/time.h>

#include "lwip/tcp.h"
#include "lwip/udp.h"

/* Sets errno and gives -1. */
static int fail(int e) {
  errno = e;
  return -1;
}

/* The int value of an option, or -1 with EINVAL for a short value. */
static int int_arg(const void *val, socklen_t len, int *out) {
  if (!val || len < sizeof(int)) return fail(EINVAL);
  *out = *(const int *)val;
  return 0;
}

/* Gives an int option. */
static int put_int(void *val, socklen_t *len, int v) {
  if (!val || !len || *len < sizeof(int)) return fail(EINVAL);
  *(int *)val = v;
  *len = sizeof(int);
  return 0;
}

/* A time-out from a struct timeval, in milliseconds. */
static int time_arg(const void *val, socklen_t len, uint32_t *ms) {
  if (!val || len < sizeof(struct timeval)) return fail(EINVAL);
  const struct timeval *tv = val;
  if (tv->tv_sec < 0 || tv->tv_usec < 0) return fail(EDOM);
  *ms = (uint32_t)tv->tv_sec * 1000u + (uint32_t)(tv->tv_usec / 1000);
  if (*ms == 0 && (tv->tv_sec || tv->tv_usec)) *ms = 1;
  return 0;
}

/* Gives a time-out as a struct timeval. */
static int put_time(void *val, socklen_t *len, uint32_t ms) {
  if (!val || !len || *len < sizeof(struct timeval)) return fail(EINVAL);
  struct timeval *tv = val;
  tv->tv_sec = (time_t)(ms / 1000);
  tv->tv_usec = (suseconds_t)((ms % 1000) * 1000);
  *len = sizeof(struct timeval);
  return 0;
}

/* Sets a socket option. */
int setsockopt(int fd, int level, int name, const void *val, socklen_t len) {
  struct dosnet_sock *s = __dosnet_sock(fd);
  if (!s) return fail(EBADF);
  int v = 0;
  struct ip_pcb *ip = NULL;
  if (s->family != AF_UNIX) ip = s->type == SOCK_STREAM ? (struct ip_pcb *)s->pcb.tcp : (struct ip_pcb *)s->pcb.udp;
  (void)ip;
  if (level == SOL_SOCKET) {
    switch (name) {
    case SO_REUSEADDR:
    case SO_REUSEPORT:
      if (int_arg(val, len, &v)) return -1;
      s->reuse = v != 0;
      if (s->type == SOCK_STREAM && s->pcb.tcp) {
        if (v) ip_set_option(s->pcb.tcp, SOF_REUSEADDR); else ip_reset_option(s->pcb.tcp, SOF_REUSEADDR);
      } else if (s->type == SOCK_DGRAM && s->pcb.udp) {
        if (v) ip_set_option(s->pcb.udp, SOF_REUSEADDR); else ip_reset_option(s->pcb.udp, SOF_REUSEADDR);
      }
      return 0;
    case SO_KEEPALIVE:
      if (int_arg(val, len, &v)) return -1;
      s->keepalive = v != 0;
      if (s->type == SOCK_STREAM && s->pcb.tcp) {
        if (v) ip_set_option(s->pcb.tcp, SOF_KEEPALIVE); else ip_reset_option(s->pcb.tcp, SOF_KEEPALIVE);
      }
      return 0;
    case SO_BROADCAST:
      if (int_arg(val, len, &v)) return -1;
      s->broadcast = v != 0;
      if (s->type == SOCK_DGRAM && s->pcb.udp) {
        if (v) ip_set_option(s->pcb.udp, SOF_BROADCAST); else ip_reset_option(s->pcb.udp, SOF_BROADCAST);
      }
      return 0;
    case SO_OOBINLINE:
      if (int_arg(val, len, &v)) return -1;
      s->oobinline = v != 0;
      return 0;
    case SO_LINGER: {
      if (!val || len < sizeof(struct linger)) return fail(EINVAL);
      const struct linger *l = val;
      s->linger_on = l->l_onoff != 0;
      s->linger_sec = l->l_linger;
      return 0;
    }
    case SO_RCVTIMEO: return time_arg(val, len, &s->rcvtimeo);
    case SO_SNDTIMEO: return time_arg(val, len, &s->sndtimeo);
    case SO_SNDBUF:
    case SO_RCVBUF:
    case SO_SNDLOWAT:
    case SO_RCVLOWAT:
    case SO_DONTROUTE:
    case SO_DEBUG:
      /* The sizes of lwIP are fixed; accept the value. */
      return int_arg(val, len, &v);
    default: return fail(ENOPROTOOPT);
    }
  }
  if (level == IPPROTO_TCP) {
    if (s->type != SOCK_STREAM || s->family == AF_UNIX) return fail(ENOPROTOOPT);
    if (int_arg(val, len, &v)) return -1;
    struct tcp_pcb *pcb = s->pcb.tcp;
    switch (name) {
    case TCP_NODELAY:
      s->nodelay = v != 0;
      if (pcb) {
        if (v) tcp_nagle_disable(pcb); else tcp_nagle_enable(pcb);
      }
      return 0;
    case TCP_KEEPIDLE:
      if (pcb) pcb->keep_idle = (u32_t)v * 1000u;
      return 0;
    case TCP_KEEPINTVL:
      if (pcb) pcb->keep_intvl = (u32_t)v * 1000u;
      return 0;
    case TCP_KEEPCNT:
      if (pcb) pcb->keep_cnt = (u32_t)v;
      return 0;
    case TCP_MAXSEG: return 0;
    default: return fail(ENOPROTOOPT);
    }
  }
  if (level == IPPROTO_IP) {
    if (s->family == AF_UNIX) return fail(ENOPROTOOPT);
    if (int_arg(val, len, &v)) return -1;
    switch (name) {
    case IP_TTL:
      if (s->type == SOCK_STREAM && s->pcb.tcp) s->pcb.tcp->ttl = (u8_t)v;
      else if (s->pcb.udp) s->pcb.udp->ttl = (u8_t)v;
      return 0;
    case IP_TOS:
      if (s->type == SOCK_STREAM && s->pcb.tcp) s->pcb.tcp->tos = (u8_t)v;
      else if (s->pcb.udp) s->pcb.udp->tos = (u8_t)v;
      return 0;
    case IP_MULTICAST_TTL:
    case IP_MULTICAST_LOOP:
    case IP_MULTICAST_IF:
      return 0;
    default: return fail(ENOPROTOOPT);
    }
  }
#if LWIP_IPV6
  if (level == IPPROTO_IPV6) {
    if (s->family != AF_INET6) return fail(ENOPROTOOPT);
    if (int_arg(val, len, &v)) return -1;
    if (name == IPV6_V6ONLY) {
      /* lwIP takes the IPv6-only choice from the address type of the
       * pcb: change it while the socket is not bound. */
      if (s->bound) return fail(EINVAL);
      u8_t t = v ? IPADDR_TYPE_V6 : IPADDR_TYPE_ANY;
      if (s->type == SOCK_STREAM && s->pcb.tcp) IP_SET_TYPE_VAL(s->pcb.tcp->local_ip, t);
      else if (s->pcb.udp) IP_SET_TYPE_VAL(s->pcb.udp->local_ip, t);
      return 0;
    }
    if (name == IPV6_UNICAST_HOPS || name == IPV6_MULTICAST_HOPS || name == IPV6_MULTICAST_LOOP)
      return 0;
    return fail(ENOPROTOOPT);
  }
#endif
  return fail(ENOPROTOOPT);
}

/* Gives the value of a socket option. */
int getsockopt(int fd, int level, int name, void *val, socklen_t *len) {
  struct dosnet_sock *s = __dosnet_sock(fd);
  if (!s) return fail(EBADF);
  if (level == SOL_SOCKET) {
    switch (name) {
    case SO_TYPE: return put_int(val, len, s->type);
    case SO_ERROR: {
      int e = s->err;
      s->err = 0;
      return put_int(val, len, e);
    }
    case SO_ACCEPTCONN: return put_int(val, len, s->state == SS_LISTEN);
    case SO_REUSEADDR:
    case SO_REUSEPORT: return put_int(val, len, s->reuse);
    case SO_KEEPALIVE: return put_int(val, len, s->keepalive);
    case SO_BROADCAST: return put_int(val, len, s->broadcast);
    case SO_OOBINLINE: return put_int(val, len, s->oobinline);
    case SO_SNDBUF: return put_int(val, len, s->family == AF_UNIX ? DOSNET_UNIX_BUF : TCP_SND_BUF);
    case SO_RCVBUF: return put_int(val, len, s->family == AF_UNIX ? DOSNET_UNIX_BUF : TCP_WND);
    case SO_SNDLOWAT:
    case SO_RCVLOWAT: return put_int(val, len, 1);
    case SO_DONTROUTE:
    case SO_DEBUG: return put_int(val, len, 0);
    case SO_RCVTIMEO: return put_time(val, len, s->rcvtimeo);
    case SO_SNDTIMEO: return put_time(val, len, s->sndtimeo);
    case SO_LINGER: {
      if (!val || !len || *len < sizeof(struct linger)) return fail(EINVAL);
      struct linger *l = val;
      l->l_onoff = s->linger_on;
      l->l_linger = s->linger_sec;
      *len = sizeof(*l);
      return 0;
    }
    default: return fail(ENOPROTOOPT);
    }
  }
  if (level == IPPROTO_TCP) {
    if (s->type != SOCK_STREAM || s->family == AF_UNIX) return fail(ENOPROTOOPT);
    struct tcp_pcb *pcb = s->pcb.tcp;
    switch (name) {
    case TCP_NODELAY: return put_int(val, len, s->nodelay);
    case TCP_MAXSEG: return put_int(val, len, pcb ? pcb->mss : TCP_MSS);
    case TCP_KEEPIDLE: return put_int(val, len, pcb ? (int)(pcb->keep_idle / 1000u) : 0);
    case TCP_KEEPINTVL: return put_int(val, len, pcb ? (int)(pcb->keep_intvl / 1000u) : 0);
    case TCP_KEEPCNT: return put_int(val, len, pcb ? (int)pcb->keep_cnt : 0);
    default: return fail(ENOPROTOOPT);
    }
  }
  if (level == IPPROTO_IP) {
    if (s->family == AF_UNIX) return fail(ENOPROTOOPT);
    switch (name) {
    case IP_TTL:
      return put_int(val, len, s->type == SOCK_STREAM ? (s->pcb.tcp ? s->pcb.tcp->ttl : 255) : s->pcb.udp->ttl);
    case IP_TOS:
      return put_int(val, len, s->type == SOCK_STREAM ? (s->pcb.tcp ? s->pcb.tcp->tos : 0) : s->pcb.udp->tos);
    default: return fail(ENOPROTOOPT);
    }
  }
#if LWIP_IPV6
  if (level == IPPROTO_IPV6 && name == IPV6_V6ONLY && s->family == AF_INET6) {
    const ip_addr_t *a = s->type == SOCK_STREAM ? (s->pcb.tcp ? &s->pcb.tcp->local_ip : NULL) : &s->pcb.udp->local_ip;
    return put_int(val, len, a && IP_GET_TYPE(a) == IPADDR_TYPE_V6);
  }
#endif
  return fail(ENOPROTOOPT);
}
