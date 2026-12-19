/* watt.c - tests the WATTCP-compatible API (<tcp.h>) on the loopback
 * interface: tcp_listen and tcp_open, the sock_wait macros, ASCII lines,
 * binary data, UDP, resolve and the time-outs. Prints ALL PASSED.
 *
 * Copyright (C) clang-retro contributors.
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception */
#include <stdio.h>
#include <string.h>
#include <tcp.h>

static int failures;
#define CHECK(c)                                     \
  do {                                               \
    if (!(c)) {                                      \
      printf("FAIL line %d: %s\n", __LINE__, #c);    \
      failures++;                                    \
    }                                                \
  } while (0)

static tcp_Socket server, client;
static udp_Socket u1, u2;

/* Runs tcp_tick on both sockets until COND is true or 5 seconds pass
 * (TCP can hold small writes for a delayed acknowledgement). */
#define TICK_UNTIL(cond)                                     \
  do {                                                       \
    longword t_ = set_timeout(5);                            \
    while (!(cond) && !chk_timeout(t_)) {                    \
      tcp_tick(&server);                                     \
      tcp_tick(&client);                                     \
    }                                                        \
  } while (0)

/* A TCP connection, lines in ASCII mode, binary data and the close. */
static void test_tcp(void) {
  int status = 0;
  longword lo = resolve("127.0.0.1");
  CHECK(lo == 0x7f000001UL);
  CHECK(tcp_listen(&server, 2000, 0, 0, NULL, 0) == 1);
  CHECK(tcp_open(&client, 0, lo, 2000, NULL) == 1);
  sock_wait_established(&client, 5, NULL, &status);
  TICK_UNTIL(sock_established(&server));
  CHECK(sock_established(&server));
  CHECK(sock_his_addr(&server) == lo);
  CHECK(strcmp(sockstate(&client), "Established") == 0);

  sock_mode(&client, TCP_MODE_ASCII);
  sock_mode(&server, TCP_MODE_ASCII);
  sock_puts(&client, "HELO dos");
  sock_printf(&client, "%s %d\r\n", "LINE", 2);
  char line[64];
  sock_wait_input(&server, 5, NULL, &status);
  CHECK(sock_gets(&server, line, sizeof(line)) == 8 && strcmp(line, "HELO dos") == 0);
  TICK_UNTIL(sock_dataready(&server) > 0);
  CHECK(sock_gets(&server, line, sizeof(line)) == 6 && strcmp(line, "LINE 2") == 0);
  CHECK(sock_gets(&server, line, sizeof(line)) == 0);

  sock_mode(&server, TCP_MODE_BINARY);
  static char out[3000], in[3000];
  for (unsigned i = 0; i < sizeof(out); i++) out[i] = (char)(i * 7);
  CHECK(sock_write(&server, out, sizeof(out)) == (int)sizeof(out));
  CHECK(sock_read(&client, in, sizeof(in)) == (int)sizeof(in));
  CHECK(memcmp(in, out, sizeof(in)) == 0);

  CHECK(sock_putc(&client, 'Z') == 'Z');
  CHECK(sock_getc(&server) == 'Z');
  char peek[4];
  sock_write(&client, "abc", 3);
  TICK_UNTIL(sock_dataready(&server) >= 3);
  CHECK(sock_preread(&server, peek, 3) == 3 && memcmp(peek, "abc", 3) == 0);
  CHECK(sock_fastread(&server, peek, 3) == 3 && memcmp(peek, "abc", 3) == 0);

  /* The client closes; the server sees the end of the connection. */
  sock_close(&client);
  sock_wait_closed(&server, 5, NULL, &status);
sock_err:
  CHECK(status == 1);
  sock_close(&server);
}

/* Two UDP sockets: one sends to the other, the other answers. */
static void test_udp(void) {
  CHECK(udp_open(&u1, 2001, 0, 0, NULL) == 1);
  CHECK(udp_open(&u2, 2002, 0x7f000001UL, 2001, NULL) == 1);
  CHECK(sock_write(&u2, "ping", 4) == 4);
  char buf[16];
  int n = 0;
  longword t = set_timeout(5);
  while (!(n = sock_dataready(&u1)) && !chk_timeout(t)) tcp_tick(&u1);
  CHECK(n == 4);
  CHECK(sock_fastread(&u1, buf, sizeof(buf)) == 4 && memcmp(buf, "ping", 4) == 0);
  CHECK(sock_his_port(&u1) == 2002);
  CHECK(sock_write(&u1, "pong", 4) == 4);
  t = set_timeout(5);
  while (!sock_dataready(&u2) && !chk_timeout(t)) tcp_tick(&u2);
  CHECK(sock_fastread(&u2, buf, sizeof(buf)) == 4 && memcmp(buf, "pong", 4) == 0);
  sock_close(&u1);
  sock_close(&u2);
}

/* A connection to a port with no listener fails. */
static void test_refused(void) {
  int status = 0;
  CHECK(tcp_open(&client, 0, 0x7f000001UL, 2999, NULL) == 1);
  sock_wait_established(&client, 5, NULL, &status);
  CHECK(0); /* not reached */
sock_err:
  CHECK(status != 0);
  CHECK(sockerr(&client) != NULL);
  sock_close(&client);
}

/* Runs the tests and prints ALL PASSED when all pass. */
int main(void) {
  sock_init(); /* no packet driver in the emulator: loopback only */
  char text[16];
  CHECK(strcmp(_inet_ntoa(text, 0x0a000102UL), "10.0.1.2") == 0);
  CHECK(_inet_addr("10.0.1.2") == 0x0a000102UL);
  longword t = set_timeout(0);
  CHECK(chk_timeout(t));
  CHECK(!chk_timeout(set_timeout(100)));
  test_tcp();
  test_udp();
  test_refused();
  if (failures == 0) printf("ALL PASSED\n");
  return failures != 0;
}
