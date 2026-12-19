/* inet.c - the text of Internet addresses: inet_addr, inet_aton,
 * inet_ntoa, inet_pton, inet_ntop and the old network functions.
 *
 * Copyright (C) clang-retro contributors.
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception */
#include "dosnet-local.h"

#include <arpa/inet.h>
#include <errno.h>
#include <string.h>

#include "lwip/ip4_addr.h"
#include "lwip/ip6_addr.h"

const struct in6_addr in6addr_any = IN6ADDR_ANY_INIT;
const struct in6_addr in6addr_loopback = IN6ADDR_LOOPBACK_INIT;

/* Converts dotted IPv4 text to an address; gives 1, or 0 for bad text. */
int inet_aton(const char *cp, struct in_addr *addr) {
  ip4_addr_t a;
  if (!ip4addr_aton(cp, &a)) return 0;
  if (addr) addr->s_addr = ip4_addr_get_u32(&a);
  return 1;
}

/* Converts dotted IPv4 text to an address, or INADDR_NONE. */
in_addr_t inet_addr(const char *cp) {
  struct in_addr a;
  return inet_aton(cp, &a) ? a.s_addr : INADDR_NONE;
}

/* Gives the dotted text of an IPv4 address, in a static buffer. */
char *inet_ntoa(struct in_addr in) {
  static char buf[INET_ADDRSTRLEN];
  ip4_addr_t a;
  ip4_addr_set_u32(&a, in.s_addr);
  return ip4addr_ntoa_r(&a, buf, sizeof(buf));
}

/* Reads the 4 parts of a dotted IPv4 address, and nothing else (no
 * octal, hex or short forms, as POSIX asks of inet_pton). */
static int pton4(const char *src, uint8_t *dst) {
  int parts = 0;
  while (parts < 4) {
    if (*src < '0' || *src > '9') return 0;
    unsigned v = 0;
    int digits = 0;
    while (*src >= '0' && *src <= '9') {
      if (digits && v == 0) return 0; /* a leading zero */
      v = v * 10 + (unsigned)(*src++ - '0');
      if (++digits > 3 || v > 255) return 0;
    }
    dst[parts++] = (uint8_t)v;
    if (parts < 4 && *src++ != '.') return 0;
  }
  return *src == 0;
}

/* Converts IPv4 or IPv6 text to an address; gives 1, 0 or -1. */
int inet_pton(int af, const char *src, void *dst) {
  if (af == AF_INET) return pton4(src, dst);
#if LWIP_IPV6
  if (af == AF_INET6) {
    ip6_addr_t a;
    if (!ip6addr_aton(src, &a)) return 0;
    memcpy(dst, a.addr, 16);
    return 1;
  }
#endif
  errno = EAFNOSUPPORT;
  return -1;
}

/* Writes the text of an IPv4 or IPv6 address to DST; gives DST or NULL. */
const char *inet_ntop(int af, const void *src, char *dst, socklen_t size) {
  char buf[INET6_ADDRSTRLEN];
  if (af == AF_INET) {
    ip4_addr_t a;
    memcpy(&a, src, 4);
    ip4addr_ntoa_r(&a, buf, sizeof(buf));
#if LWIP_IPV6
  } else if (af == AF_INET6) {
    ip6_addr_t a;
    memset(&a, 0, sizeof(a));
    memcpy(a.addr, src, 16);
    const uint8_t *b = src;
    static const uint8_t mapped[12] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xff, 0xff};
    if (!memcmp(b, mapped, 12)) {
      /* ::ffff:a.b.c.d */
      ip4_addr_t v4;
      memcpy(&v4, b + 12, 4);
      strcpy(buf, "::ffff:");
      ip4addr_ntoa_r(&v4, buf + 7, sizeof(buf) - 7);
    } else {
      ip6addr_ntoa_r(&a, buf, sizeof(buf));
      /* RFC 5952 text is in lower case. */
      for (char *c = buf; *c; c++)
        if (*c >= 'A' && *c <= 'F') *c = (char)(*c - 'A' + 'a');
    }
#endif
  } else {
    errno = EAFNOSUPPORT;
    return NULL;
  }
  if (strlen(buf) + 1 > size) {
    errno = ENOSPC;
    return NULL;
  }
  strcpy(dst, buf);
  return dst;
}

/* Converts dotted text to a network number in host order. */
in_addr_t inet_network(const char *cp) {
  in_addr_t a = inet_addr(cp);
  return a == INADDR_NONE ? a : ntohl(a);
}

/* The class of an address in host order: the bits of the network part. */
static int net_bits(in_addr_t h) {
  if ((h & 0x80000000u) == 0) return 8;
  if ((h & 0xc0000000u) == 0x80000000u) return 16;
  return 24;
}

/* Gives the local part of an IPv4 address (classful). */
in_addr_t inet_lnaof(struct in_addr in) {
  in_addr_t h = ntohl(in.s_addr);
  return h & (0xffffffffu >> net_bits(h));
}

/* Gives the network part of an IPv4 address (classful). */
in_addr_t inet_netof(struct in_addr in) {
  in_addr_t h = ntohl(in.s_addr);
  return h >> (32 - net_bits(h));
}

/* Makes an IPv4 address from a network number and a local part. */
struct in_addr inet_makeaddr(in_addr_t net, in_addr_t host) {
  struct in_addr a;
  in_addr_t h;
  if (net < 128)
    h = (net << 24) | (host & 0xffffffu);
  else if (net < 65536)
    h = (net << 16) | (host & 0xffffu);
  else
    h = (net << 8) | (host & 0xffu);
  a.s_addr = htonl(h);
  return a;
}
