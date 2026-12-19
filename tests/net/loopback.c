/* loopback.c - the network library (-lsocket) on the loopback interface,
 * which works without a packet driver: TCP with blocking and non-blocking
 * sockets, accept, poll and select, read and write on sockets, the end of
 * the data and a refused connection; UDP; socketpair; the socket options;
 * fcntl and ioctl; the address text functions and getaddrinfo. Prints ALL
 * PASSED.
 *
 * Copyright (C) clang-retro contributors.
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception */
#include <arpa/inet.h>
#include <dosnet.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <sys/select.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

static int failures;
#define CHECK(c)                                     \
  do {                                               \
    if (!(c)) {                                      \
      printf("FAIL line %d: %s\n", __LINE__, #c);    \
      failures++;                                    \
    }                                                \
  } while (0)

/* Fills a loopback address with a port in host order. */
static void loop_addr(struct sockaddr_in *a, unsigned port) {
  memset(a, 0, sizeof(*a));
  a->sin_family = AF_INET;
  a->sin_port = htons((unsigned short)port);
  a->sin_addr.s_addr = htonl(INADDR_LOOPBACK);
}

/* A listening TCP socket on a free port of 127.0.0.1; sets *port. */
static int make_listener(unsigned *port) {
  int l = socket(AF_INET, SOCK_STREAM, 0);
  CHECK(l >= 0);
  int on = 1;
  CHECK(setsockopt(l, SOL_SOCKET, SO_REUSEADDR, &on, sizeof(on)) == 0);
  struct sockaddr_in a;
  loop_addr(&a, 0);
  CHECK(bind(l, (struct sockaddr *)&a, sizeof(a)) == 0);
  CHECK(listen(l, 4) == 0);
  socklen_t len = sizeof(a);
  CHECK(getsockname(l, (struct sockaddr *)&a, &len) == 0);
  *port = ntohs(a.sin_port);
  CHECK(*port != 0);
  return l;
}

/* TCP: blocking connect, accept, data both ways, read and write, and the
 * end of the data. */
static void test_tcp(void) {
  unsigned port;
  int l = make_listener(&port);
  int c = socket(AF_INET, SOCK_STREAM, 0);
  struct sockaddr_in a;
  loop_addr(&a, port);
  CHECK(connect(c, (struct sockaddr *)&a, sizeof(a)) == 0);
  struct sockaddr_in peer;
  socklen_t plen = sizeof(peer);
  int s = accept(l, (struct sockaddr *)&peer, &plen);
  CHECK(s >= 0);
  CHECK(peer.sin_addr.s_addr == htonl(INADDR_LOOPBACK));
  plen = sizeof(peer);
  CHECK(getpeername(c, (struct sockaddr *)&peer, &plen) == 0 && ntohs(peer.sin_port) == port);

  CHECK(send(c, "hello", 5, 0) == 5);
  char buf[64];
  memset(buf, 0, sizeof(buf));
  CHECK(recv(s, buf, sizeof(buf), 0) == 5 && !strcmp(buf, "hello"));
  CHECK(write(s, "world!", 6) == 6);
  memset(buf, 0, sizeof(buf));
  CHECK(recv(c, buf, 3, MSG_PEEK) == 3 && !memcmp(buf, "wor", 3));
  CHECK(read(c, buf, sizeof(buf)) == 6 && !memcmp(buf, "world!", 6));

  /* A larger block, which takes several segments and window updates. */
  static char big[6000], back[6000];
  for (unsigned i = 0; i < sizeof(big); i++) big[i] = (char)(i * 7);
  int fl = fcntl(s, F_GETFL);
  CHECK(fcntl(s, F_SETFL, fl | O_NONBLOCK) == 0);
  size_t sent = 0, got = 0;
  while (got < sizeof(big)) {
    if (sent < sizeof(big)) {
      ssize_t n = send(c, big + sent, sizeof(big) - sent, MSG_DONTWAIT);
      if (n > 0) sent += (size_t)n;
      else CHECK(errno == EWOULDBLOCK);
    }
    ssize_t n = recv(s, back + got, sizeof(back) - got, 0);
    if (n > 0) got += (size_t)n;
    else if (n < 0) CHECK(errno == EWOULDBLOCK);
    else break;
  }
  CHECK(got == sizeof(big) && !memcmp(big, back, sizeof(big)));

  /* ioctl and the end of the data. */
  int avail = -1;
  CHECK(ioctl(s, FIONREAD, &avail) == 0 && avail == 0);
  CHECK(recv(s, buf, 1, 0) == -1 && errno == EWOULDBLOCK);
  CHECK(shutdown(c, SHUT_WR) == 0);
  struct pollfd pf = {s, POLLIN, 0};
  CHECK(poll(&pf, 1, 2000) == 1 && (pf.revents & POLLIN));
  CHECK(recv(s, buf, sizeof(buf), 0) == 0);

  struct stat st;
  CHECK(fstat(s, &st) == 0 && S_ISSOCK(st.st_mode));
  CHECK(!isatty(s));
  CHECK(close(s) == 0);
  CHECK(close(c) == 0);
  CHECK(close(l) == 0);
  CHECK(close(l) == -1 && errno == EBADF);
}

/* TCP: a non-blocking connect with select, and a refused connection. */
static void test_nonblocking(void) {
  unsigned port;
  int l = make_listener(&port);
  int c = socket(AF_INET, SOCK_STREAM, 0);
  int on = 1;
  CHECK(ioctl(c, FIONBIO, &on) == 0);
  struct sockaddr_in a;
  loop_addr(&a, port);
  int r = connect(c, (struct sockaddr *)&a, sizeof(a));
  CHECK(r == 0 || errno == EINPROGRESS);
  fd_set wr, rd;
  FD_ZERO(&wr);
  FD_SET(c, &wr);
  struct timeval tv = {2, 0};
  CHECK(select(c + 1, NULL, &wr, NULL, &tv) == 1 && FD_ISSET(c, &wr));
  int err = -1;
  socklen_t len = sizeof(err);
  CHECK(getsockopt(c, SOL_SOCKET, SO_ERROR, &err, &len) == 0 && err == 0);
  FD_ZERO(&rd);
  FD_SET(l, &rd);
  tv.tv_sec = 2;
  CHECK(select(l + 1, &rd, NULL, NULL, &tv) == 1 && FD_ISSET(l, &rd));
  int s = accept(l, NULL, NULL);
  CHECK(s >= 0);
  close(s);
  close(c);
  close(l);

  /* No listener on the port now. */
  c = socket(AF_INET, SOCK_STREAM, 0);
  CHECK(connect(c, (struct sockaddr *)&a, sizeof(a)) == -1 && errno == ECONNREFUSED);
  close(c);
}

/* UDP: datagrams to the socket itself, and with connect. */
static void test_udp(void) {
  int u = socket(AF_INET, SOCK_DGRAM, 0);
  CHECK(u >= 0);
  struct sockaddr_in a, from;
  loop_addr(&a, 0);
  CHECK(bind(u, (struct sockaddr *)&a, sizeof(a)) == 0);
  socklen_t len = sizeof(a);
  CHECK(getsockname(u, (struct sockaddr *)&a, &len) == 0);
  CHECK(sendto(u, "one", 3, 0, (struct sockaddr *)&a, sizeof(a)) == 3);
  CHECK(sendto(u, "two!", 4, 0, (struct sockaddr *)&a, sizeof(a)) == 4);
  char buf[16];
  len = sizeof(from);
  CHECK(recvfrom(u, buf, sizeof(buf), 0, (struct sockaddr *)&from, &len) == 3);
  CHECK(!memcmp(buf, "one", 3) && from.sin_port == a.sin_port);
  CHECK(connect(u, (struct sockaddr *)&a, sizeof(a)) == 0);
  CHECK(recv(u, buf, sizeof(buf), 0) == 4 && !memcmp(buf, "two!", 4));
  CHECK(send(u, "x", 1, 0) == 1);
  CHECK(recv(u, buf, sizeof(buf), 0) == 1);
  int type = 0;
  len = sizeof(type);
  CHECK(getsockopt(u, SOL_SOCKET, SO_TYPE, &type, &len) == 0 && type == SOCK_DGRAM);
  close(u);
}

/* socketpair: AF_UNIX streams in the program. */
static void test_socketpair(void) {
  int sv[2];
  CHECK(socketpair(AF_UNIX, SOCK_STREAM, 0, sv) == 0);
  CHECK(write(sv[0], "pair", 4) == 4);
  char buf[8];
  CHECK(read(sv[1], buf, sizeof(buf)) == 4 && !memcmp(buf, "pair", 4));
  close(sv[0]);
  CHECK(read(sv[1], buf, sizeof(buf)) == 0);
  close(sv[1]);
}

/* The options of a TCP socket. */
static void test_options(void) {
  int s = socket(AF_INET, SOCK_STREAM, 0);
  int on = 1, v = 0;
  socklen_t len = sizeof(v);
  CHECK(setsockopt(s, IPPROTO_TCP, TCP_NODELAY, &on, sizeof(on)) == 0);
  CHECK(getsockopt(s, IPPROTO_TCP, TCP_NODELAY, &v, &len) == 0 && v == 1);
  struct timeval tv = {1, 500000}, tv2;
  CHECK(setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv)) == 0);
  len = sizeof(tv2);
  CHECK(getsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv2, &len) == 0 && tv2.tv_sec == 1 &&
        tv2.tv_usec == 500000);
  CHECK(setsockopt(s, SOL_SOCKET, 0x7777, &on, sizeof(on)) == -1 && errno == ENOPROTOOPT);
  close(s);
  CHECK(socket(AF_INET, SOCK_RAW, 0) == -1);
  CHECK(socket(99, SOCK_STREAM, 0) == -1 && errno == EAFNOSUPPORT);
  CHECK(send(0, "x", 1, 0) == -1 && errno == ENOTSOCK);
}

/* The text of addresses, and name lookup without DNS. */
static void test_names(void) {
  struct in_addr in;
  CHECK(inet_aton("10.0.2.15", &in) && in.s_addr == htonl(0x0a00020f));
  CHECK(!strcmp(inet_ntoa(in), "10.0.2.15"));
  CHECK(inet_addr("1.2.3.4") == htonl(0x01020304));
  CHECK(inet_addr("bad") == INADDR_NONE);
  unsigned char b4[4];
  CHECK(inet_pton(AF_INET, "192.168.1.200", b4) == 1 && b4[3] == 200);
  CHECK(inet_pton(AF_INET, "192.168.01.1", b4) == 0);
  char text[INET6_ADDRSTRLEN];
  CHECK(inet_ntop(AF_INET, b4, text, sizeof(text)) && !strcmp(text, "192.168.1.200"));
#ifndef __I86__
  unsigned char b6[16];
  CHECK(inet_pton(AF_INET6, "fe80::1", b6) == 1 && b6[0] == 0xfe && b6[15] == 1);
  CHECK(inet_ntop(AF_INET6, b6, text, sizeof(text)) && !strcmp(text, "fe80::1"));
#endif
  struct hostent *h = gethostbyname("localhost");
  CHECK(h && h->h_addrtype == AF_INET &&
        ((struct in_addr *)h->h_addr_list[0])->s_addr == htonl(INADDR_LOOPBACK));
  struct addrinfo hints, *res = NULL;
  memset(&hints, 0, sizeof(hints));
  hints.ai_family = AF_INET;
  hints.ai_socktype = SOCK_STREAM;
  CHECK(getaddrinfo("127.0.0.1", "http", &hints, &res) == 0 && res);
  if (res) {
    CHECK(((struct sockaddr_in *)res->ai_addr)->sin_port == htons(80));
    CHECK(res->ai_next == NULL);
    freeaddrinfo(res);
  }
  CHECK(getaddrinfo("127.0.0.1", "nosuchservice", &hints, &res) == EAI_SERVICE);
  struct servent *se = getservbyname("telnet", "tcp");
  CHECK(se && se->s_port == htons(23));
  struct protoent *pe = getprotobyname("udp");
  CHECK(pe && pe->p_proto == 17);
  struct sockaddr_in a;
  loop_addr(&a, 21);
  char host[32], serv[16];
  CHECK(getnameinfo((struct sockaddr *)&a, sizeof(a), host, sizeof(host), serv, sizeof(serv), 0) ==
        0);
  CHECK(!strcmp(host, "localhost") && !strcmp(serv, "ftp"));
}

/* Runs the tests and prints ALL PASSED when all pass. */
int main(void) {
  /* Without a packet driver, only the loopback works. */
  if (dosnet_init() != 0) CHECK(dosnet_error == DOSNET_NO_DRIVER);
  test_tcp();
  test_nonblocking();
  test_udp();
  test_socketpair();
  test_options();
  test_names();
  if (failures == 0) printf("ALL PASSED\n");
  return failures != 0;
}
