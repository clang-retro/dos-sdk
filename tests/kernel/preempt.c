/*
 * Tests the switches on the timer (milestone 3 of the process kernel).
 * The parent and the child run busy loops that do not call DOS or the
 * kernel, so only a timer switch lets the other process run.
 *
 * Prints "ALL PASSED" when all checks pass.
 */
#include <dos.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

/* The BIOS tick count (0040:006Ch), low word: in 32-bit DOS at its linear
 * address. */
#ifdef __DPMI__
#define BIOS_TICKS ((volatile unsigned short *)0x46c)
#else
#define BIOS_TICKS ((volatile unsigned short __far *)MK_FP(0x40, 0x6c))
#endif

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
 * Waits for N timer ticks in a busy loop that reads the BIOS tick count
 * (0040h:006Ch) and does not call DOS.
 *
 *   n  the number of ticks
 */
static void spin(unsigned n) {
  unsigned short start = *BIOS_TICKS;
  while ((unsigned short)(*BIOS_TICKS - start) < n)
    ;
}

/*
 * Reads the file NAME into BUF (at most LEN - 1 bytes) and ends it with a
 * zero byte.
 */
static void slurp(const char *name, char *buf, int len) {
  memset(buf, 0, len);
  int fd = open(name, O_RDONLY);
  if (fd >= 0) {
    read(fd, buf, len - 1);
    close(fd);
  }
}

int main(void) {
  /* The child writes at once and ends. The parent writes after a busy
   * wait of 6 ticks: the child can write first only when the timer
   * stops the parent. */
  int fd = open("ORDER.TXT", O_WRONLY | O_CREAT | O_TRUNC, 0666);
  fflush(stdout);
  pid_t c = fork();
  if (c < 0) {
    perror("fork");
    return 1;
  }
  if (c == 0) {
    write(fd, "c", 1);
    _exit(0);
  }
  spin(6);
  write(fd, "p", 1);
  close(fd);
  int st = -1;
  waitpid(c, &st, 0);
  char buf[16];
  slurp("ORDER.TXT", buf, sizeof buf);
  check("preempt", strcmp(buf, "cp") == 0);

  /* Two busy processes take turns: each writes its letter, then spins
   * for 4 ticks, 3 times. Both letters must show before the end. */
  fd = open("MIX.TXT", O_WRONLY | O_CREAT | O_TRUNC, 0666);
  fflush(stdout);
  c = fork();
  const char *me = c == 0 ? "c" : "p";
  for (int i = 0; i < 3; i++) {
    write(fd, me, 1);
    spin(4);
  }
  close(fd);
  if (c == 0)
    _exit(7);
  waitpid(c, &st, 0);
  check("status", WIFEXITED(st) && WEXITSTATUS(st) == 7);
  slurp("MIX.TXT", buf, sizeof buf);
  printf("mix: %s\n", buf);
  check("mix", strlen(buf) == 6 && strcmp(buf, "pppccc") != 0 &&
                   strcmp(buf, "cccppp") != 0);

  if (!failed)
    printf("ALL PASSED\n");
  return failed;
}
