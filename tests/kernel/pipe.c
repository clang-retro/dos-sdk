/*
 * Tests the pipes, the signals and the process groups of the process
 * kernel: 64 KiB through a pipe, the end of the data, a broken pipe,
 * dup2 of a pipe to standard output, kill, killpg, a signal handler,
 * SIGCHLD and a signal that stops a read.
 *
 * Prints "ALL PASSED" when all checks pass.
 */
#include <errno.h>
#include <sched.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

static int failed;

/*
 * Prints the result of one check.
 *
 *   name  the name of the check
 *   ok    nonzero when the check passed
 */
static void check(const char *name, int ok) {
  printf("%s %s\n", name, ok ? "ok" : "FAILED");
  if (!ok)
    failed = 1;
}

/*
 * Starts a child process that runs FN with ARG, then ends with the value
 * that FN returns.
 *
 * Returns the process ID of the child.
 */
static pid_t spawn(int (*fn)(int), int arg) {
  fflush(stdout);
  pid_t c = fork();
  if (c == 0)
    _exit(fn(arg));
  return c;
}

/* The byte at offset I of the test data. */
static unsigned char pattern(long i) { return (unsigned char)(i * 7 + (i >> 8)); }

enum { BIG = 65536L / 512 }; /* blocks of 512 bytes in 64 KiB */

/* Child: writes 64 KiB of the pattern to FD, in blocks of 512 bytes. */
static int writer(int fd) {
  static unsigned char b[512];
  for (int k = 0; k < BIG; k++) {
    for (int i = 0; i < 512; i++)
      b[i] = pattern((long)k * 512 + i);
    if (write(fd, b, sizeof b) != (int)sizeof b)
      return 1;
  }
  close(fd);
  return 0;
}

/* Child: runs forever and does not call DOS. */
static int spinner(int unused) {
  (void)unused;
  for (volatile long i = 0;; i++)
    ;
  return 0;
}

static volatile int got_usr1;

/* The handler of SIGUSR1. */
static void on_usr1(int sig) {
  (void)sig;
  got_usr1 = 1;
}

/* Child: tells the parent on FD that its handler is ready, then waits
 * for SIGUSR1 and ends with 5. */
static int waiter(int fd) {
  signal(SIGUSR1, on_usr1);
  write(fd, "r", 1);
  while (!got_usr1)
    sched_yield();
  return 5;
}

/* Child: reads a pipe that no process writes to (FD); a signal ends it. */
static int reader(int fd) {
  char c;
  read(fd, &c, 1);
  return 9;
}

static volatile int got_chld;

/* The handler of SIGCHLD. */
static void on_chld(int sig) {
  (void)sig;
  got_chld = 1;
}

int main(void) {
  int p[2], st = -1;

  /* 64 KiB from a child to the parent; then the end of the data. */
  check("pipe", pipe(p) == 0);
  pid_t c = spawn(writer, p[1]);
  close(p[1]);
  long total = 0;
  int good = 1;
  static unsigned char b[700];
  for (;;) {
    int n = read(p[0], b, sizeof b);
    if (n <= 0)
      break;
    for (int i = 0; i < n; i++)
      good &= b[i] == pattern(total + i);
    total += n;
  }
  close(p[0]);
  waitpid(c, &st, 0);
  printf("bytes: %ld\n", total);
  check("pipe-64k", total == 65536L && good);
  check("pipe-eof", WIFEXITED(st) && WEXITSTATUS(st) == 0);

  /* A write with no reader: EPIPE, and SIGPIPE (ignored here). */
  signal(SIGPIPE, SIG_IGN);
  pipe(p);
  close(p[0]);
  errno = 0;
  check("epipe", write(p[1], "x", 1) == -1 && errno == EPIPE);
  close(p[1]);

  /* dup2 of the pipe to standard output in the child. */
  pipe(p);
  fflush(stdout);
  c = fork();
  if (c == 0) {
    dup2(p[1], 1);
    close(p[0]);
    close(p[1]);
    printf("hello from child\n");
    fflush(stdout);
    _exit(0);
  }
  close(p[1]);
  char line[64] = {0};
  int n = 0, r;
  while (n < (int)sizeof line - 1 && (r = read(p[0], line + n, sizeof line - 1 - n)) > 0)
    n += r;
  close(p[0]);
  waitpid(c, &st, 0);
  check("dup2", strcmp(line, "hello from child\n") == 0);

  /* SIGKILL ends a child that never calls DOS. */
  c = spawn(spinner, 0);
  sched_yield();
  check("kill", kill(c, SIGKILL) == 0);
  waitpid(c, &st, 0);
  check("kill-status", WIFSIGNALED(st) && WTERMSIG(st) == SIGKILL);
  check("kill-esrch", kill(c, 0) == -1 && errno == ESRCH);

  /* A handler in the child runs. */
  pipe(p);
  c = spawn(waiter, p[1]);
  char ready = 0;
  read(p[0], &ready, 1);
  kill(c, SIGUSR1);
  waitpid(c, &st, 0);
  close(p[0]);
  close(p[1]);
  check("handler", ready == 'r' && WIFEXITED(st) && WEXITSTATUS(st) == 5);

  /* SIGTERM ends a child that waits to read a pipe; SIGCHLD comes. */
  signal(SIGCHLD, on_chld);
  pipe(p);
  c = spawn(reader, p[0]);
  sched_yield();
  kill(c, SIGTERM);
  waitpid(c, &st, 0);
  close(p[0]);
  close(p[1]);
  check("term-read", WIFSIGNALED(st) && WTERMSIG(st) == SIGTERM);
  check("sigchld", got_chld);

  /* A process group: the child leads its own, and killpg ends it. */
  c = spawn(spinner, 0);
  check("setpgid", setpgid(c, c) == 0 && getpgid(c) == c);
  check("pgrp", getpgrp() == getpid());
  check("killpg", killpg(c, SIGKILL) == 0);
  waitpid(c, &st, 0);
  check("killpg-status", WIFSIGNALED(st) && WTERMSIG(st) == SIGKILL);

  if (!failed)
    printf("ALL PASSED\n");
  return failed;
}
