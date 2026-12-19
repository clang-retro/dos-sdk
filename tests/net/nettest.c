/* nettest.c - the network library over a real packet driver: QEMU's
 * NE2000 with the Crynwr NE2000 driver, on QEMU's user network
 * (tests/net/qemu-run.sh). It gets an address with DHCP, then:
 *
 *   - TCP: connects to the echo server of the host (10.0.2.2, the port in
 *     ECHO_PORT), sends 20000 bytes and reads them back;
 *   - UDP: sends a datagram to the UDP echo server of the host on the same
 *     port and reads the answer;
 *   - TCP listen: accepts the connection that the host makes to port 7000
 *     (forwarded by QEMU) and sends a line to it;
 *   - DNS: looks up "dns-test.example" (QEMU gives the host's answer; the
 *     test passes with an address or with "not found").
 *
 * It prints each result and ALL PASSED.
 *
 * Copyright (C) clang-retro contributors.
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception */
#include <arpa/inet.h>
#include <dosnet.h>
#include <errno.h>
#include <netdb.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/time.h>
#include <sys/socket.h>
#include <unistd.h>

static int failures;
#define CHECK(c)                                     \
  do {                                               \
    if (!(c)) {                                      \
      printf("FAIL line %d: %s (errno %d)\n", __LINE__, #c, errno); \
      failures++;                                    \
    }                                                \
  } while (0)

/* The address of the host on QEMU's user network, with a port. */
static void host_addr(struct sockaddr_in *a, unsigned port) {
  memset(a, 0, sizeof(*a));
  a->sin_family = AF_INET;
  a->sin_port = htons((unsigned short)port);
  a->sin_addr.s_addr = inet_addr("10.0.2.2");
}

/* The byte at position I of the TCP test stream. */
static char pattern(size_t i) { return (char)(i * 13 + 1); }

/* TCP to the echo server: 20000 bytes there and back. The test makes
 * the bytes from their position, thus it needs no large buffers (the
 * medium model has 64 KiB for all data). */
static void test_tcp_echo(unsigned port) {
  enum { TOTAL = 20000 };
  int s = socket(AF_INET, SOCK_STREAM, 0);
  struct sockaddr_in a;
  host_addr(&a, port);
  CHECK(connect(s, (struct sockaddr *)&a, sizeof(a)) == 0);
  char buf[512];
  size_t sent = 0, got = 0, bad = 0;
  int fl = 1;
  CHECK(ioctl(s, FIONBIO, &fl) == 0);
  while (got < TOTAL) {
    if (sent < TOTAL) {
      size_t len = TOTAL - sent < sizeof(buf) ? TOTAL - sent : sizeof(buf);
      for (size_t i = 0; i < len; i++) buf[i] = pattern(sent + i);
      ssize_t n = send(s, buf, len, 0);
      if (n > 0) sent += (size_t)n;
    }
    struct pollfd p = {s, POLLIN, 0};
    if (poll(&p, 1, 5000) <= 0) break;
    ssize_t n = recv(s, buf, sizeof(buf), 0);
    if (n <= 0 && errno != EWOULDBLOCK) break;
    for (ssize_t i = 0; i < n; i++)
      if (buf[i] != pattern(got + (size_t)i)) bad++;
    if (n > 0) got += (size_t)n;
  }
  CHECK(got == TOTAL && bad == 0);
  printf("tcp echo: %u bytes\n", (unsigned)got);
  close(s);
}

/* UDP to the echo server. */
static void test_udp_echo(unsigned port) {
  int u = socket(AF_INET, SOCK_DGRAM, 0);
  struct sockaddr_in a, from;
  host_addr(&a, port);
  struct timeval tv = {3, 0};
  CHECK(setsockopt(u, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv)) == 0);
  char buf[64];
  ssize_t n = -1;
  /* The first datagram can go before ARP has the host's address. */
  for (int tries = 0; tries < 3 && n < 0; tries++) {
    CHECK(sendto(u, "datagram", 8, 0, (struct sockaddr *)&a, sizeof(a)) == 8);
    socklen_t len = sizeof(from);
    n = recvfrom(u, buf, sizeof(buf), 0, (struct sockaddr *)&from, &len);
  }
  CHECK(n == 8 && !memcmp(buf, "datagram", 8));
  printf("udp echo: %d bytes\n", (int)n);
  close(u);
}

/* Accept a connection that the host makes through QEMU's forwarding. */
static void test_listen(void) {
  int l = socket(AF_INET, SOCK_STREAM, 0);
  struct sockaddr_in a;
  memset(&a, 0, sizeof(a));
  a.sin_family = AF_INET;
  a.sin_port = htons(7000);
  CHECK(bind(l, (struct sockaddr *)&a, sizeof(a)) == 0);
  CHECK(listen(l, 2) == 0);
  printf("listening\n");
  fflush(stdout);
  struct pollfd p = {l, POLLIN, 0};
  CHECK(poll(&p, 1, 30000) == 1);
  int s = accept(l, NULL, NULL);
  CHECK(s >= 0);
  if (s >= 0) {
    const char *line = "hello from DOS\r\n";
    CHECK(send(s, line, strlen(line), 0) == (ssize_t)strlen(line));
    close(s);
  }
  close(l);
}

/* DNS through QEMU's resolver. */
static void test_dns(void) {
  struct addrinfo hints, *res = NULL;
  memset(&hints, 0, sizeof(hints));
  hints.ai_family = AF_INET;
  int r = getaddrinfo("dns-test.example", "80", &hints, &res);
  CHECK(r == 0 || r == EAI_NONAME || r == EAI_AGAIN);
  printf("dns: %s\n", r == 0 ? "found" : gai_strerror(r));
  if (res) freeaddrinfo(res);
}

/* Runs the tests and prints ALL PASSED when all pass. */
int main(void) {
  const char *p = getenv("ECHO_PORT");
  unsigned port = p ? (unsigned)atoi(p) : 7777;
  if (dosnet_init() != 0) {
    printf("FAIL dosnet_init: error %d\n", dosnet_error);
    return 1;
  }
  struct in_addr ip;
  ip.s_addr = dosnet_ipaddr();
  printf("address: %s\n", inet_ntoa(ip));
  CHECK(ip.s_addr == inet_addr("10.0.2.15"));
  test_tcp_echo(port);
  test_udp_echo(port);
  test_listen();
  test_dns();
  if (failures == 0) printf("ALL PASSED\n");
  return failures != 0;
}
