/* fdops.c - descriptors that are not DOS handles (<sys/fdops.h>): a table
 * of functions gets read, write, close, fcntl, ioctl, fstat, isatty and
 * lseek for the descriptors from __MSDOS_FDOPS_BASE up, as a network
 * library does for its sockets. Also fcntl on DOS handles. Prints ALL
 * PASSED.
 *
 * Copyright (C) clang-retro contributors.
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception */
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/fdops.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef __I86__
#include <io.h>
#else
#include <sys/ioctl.h>
#endif

static int failures;
#define CHECK(c)                                          \
  do {                                                    \
    if (!(c)) {                                           \
      printf("FAIL line %d: %s\n", __LINE__, #c);         \
      failures++;                                         \
    }                                                     \
  } while (0)

#define FAKE_FD (__MSDOS_FDOPS_BASE + 5)
static char stored[16];
static int closed, last_cmd;
static long last_arg;

/* Gives the bytes that the last write stored. */
static ssize_t fake_read(int fd, void *buf, size_t n) {
  (void)fd;
  size_t len = strlen(stored);
  if (n > len) n = len;
  memcpy(buf, stored, n);
  return (ssize_t)n;
}

/* Stores the bytes, without a text-mode change. */
static ssize_t fake_write(int fd, const void *buf, size_t n) {
  (void)fd;
  if (n >= sizeof(stored)) n = sizeof(stored) - 1;
  memcpy(stored, buf, n);
  stored[n] = 0;
  return (ssize_t)n;
}

/* Counts the closes. */
static int fake_close(int fd) {
  (void)fd;
  closed++;
  return 0;
}

/* Keeps the command and the argument, and gives 42. */
static int fake_fcntl(int fd, int cmd, long arg) {
  (void)fd;
  last_cmd = cmd;
  last_arg = arg;
  return 42;
}

/* Writes 7 to the argument. */
static int fake_ioctl(int fd, unsigned long req, void *arg) {
  (void)fd;
  (void)req;
  *(int *)arg = 7;
  return 0;
}

/* A socket. */
static int fake_fstat(int fd, struct stat *st) {
  (void)fd;
  memset(st, 0, sizeof(*st));
  st->st_mode = S_IFSOCK | 0666;
  return 0;
}

static const struct __msdos_fdops fake_ops = {fake_read,  fake_write, fake_close,
                                              fake_fcntl, fake_ioctl, fake_fstat};

/* Runs the tests and prints ALL PASSED when all pass. */
int main(void) {
  char buf[16];
  struct stat st;
  int v = 0;

  /* Without a table, the descriptor is not open. */
  errno = 0;
  CHECK(write(FAKE_FD, "x", 1) == -1 && errno == EBADF);

  __msdos_fdops = &fake_ops;
  CHECK(write(FAKE_FD, "a\nb", 3) == 3);
  CHECK(strcmp(stored, "a\nb") == 0);
  memset(buf, 0, sizeof(buf));
  CHECK(read(FAKE_FD, buf, sizeof(buf)) == 3 && strcmp(buf, "a\nb") == 0);
  CHECK(fcntl(FAKE_FD, F_SETFL, O_NONBLOCK) == 42);
  CHECK(last_cmd == F_SETFL && last_arg == O_NONBLOCK);
  CHECK(ioctl(FAKE_FD, 0x667e, &v) == 0 && v == 7);
  CHECK(fstat(FAKE_FD, &st) == 0 && S_ISSOCK(st.st_mode));
  CHECK(!isatty(FAKE_FD));
  errno = 0;
  CHECK(lseek(FAKE_FD, 0, SEEK_SET) == -1 && errno == ESPIPE);
  CHECK(close(FAKE_FD) == 0 && closed == 1);

  /* fcntl on DOS handles. */
  int fd = open("FDOPS.TMP", O_CREAT | O_RDWR | O_TRUNC | O_BINARY, 0666);
  CHECK(fd >= 0);
  CHECK(fcntl(fd, F_GETFD) == 0);
  CHECK((fcntl(fd, F_GETFL) & O_ACCMODE) == O_RDWR);
  CHECK(fcntl(fd, F_SETFL, O_APPEND) == 0);
  CHECK(fcntl(fd, F_GETFL) & O_APPEND);
  int nfd = fcntl(fd, F_DUPFD, 10);
  CHECK(nfd >= 10);
  CHECK(write(nfd, "dup", 3) == 3);
  close(nfd);
  close(fd);
  unlink("FDOPS.TMP");
  errno = 0;
  CHECK(fcntl(fd, F_GETFL) == -1 && errno == EBADF);

  if (failures == 0) printf("ALL PASSED\n");
  return failures != 0;
}
