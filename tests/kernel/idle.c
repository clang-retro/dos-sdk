/*
 * Tests the switch on INT 28h, which DOS calls while it waits for a key.
 * The parent turns the interrupts off, so the timer cannot stop it, and
 * calls INT 28h until a key is in the BIOS keyboard buffer. Only a switch
 * on INT 28h lets the child run and put that key in the buffer.
 *
 * In 32-bit DOS the kernel is a part of the C library and does not switch
 * on INT 28h: the test is skipped there.
 *
 * Prints "ALL PASSED" when all checks pass.
 */
#include <dos.h>
#include <stdio.h>
#include <sys/wait.h>
#include <unistd.h>

/* The most INT 28h calls that the parent makes. */
enum { TRIES = 30000 };

/* The key that the child puts in the buffer: 'k' and its scan code. */
enum { KEY = 0x256b };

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

#ifndef __DPMI__
/* The head and the tail of the BIOS keyboard buffer (0040:001Ah and
 * 0040:001Ch): the buffer is empty when they are equal. */
#define KBD_HEAD (*(volatile unsigned short __far *)MK_FP(0x40, 0x1a))
#define KBD_TAIL (*(volatile unsigned short __far *)MK_FP(0x40, 0x1c))

/*
 * Calls INT 16h function AH with CX = CX.
 *
 * Returns AX.
 */
static unsigned bios_key(unsigned char ah, unsigned cx) {
  union REGS r;
  r.h.ah = ah;
  r.x.cx = cx;
  int86(0x16, &r, &r);
  return r.x.ax;
}

int main(void) {
  /* Empty the keyboard buffer. */
  KBD_HEAD = KBD_TAIL;
  fflush(stdout);
  /* Fork with the interrupts off: both processes return with them off. */
  _disable();
  pid_t c = fork();
  if (c < 0) {
    _enable();
    perror("fork");
    return 1;
  }
  if (c == 0) {
    _enable();
    bios_key(0x05, KEY);
    _exit(0);
  }
  unsigned n = 0;
  while (n < TRIES && KBD_HEAD == KBD_TAIL) {
    __asm__ volatile("int $0x28");
    n++;
  }
  _enable();
  int got = KBD_HEAD != KBD_TAIL;
  check("idle", got);
  printf("INT 28h calls: %u\n", n);
  if (got)
    check("key", bios_key(0x00, 0) == KEY);
  int st = -1;
  waitpid(c, &st, 0);
  check("status", WIFEXITED(st) && WEXITSTATUS(st) == 0);
  if (!failed)
    printf("ALL PASSED\n");
  return failed;
}
#else
int main(void) {
  printf("32-bit DOS: skipped\nALL PASSED\n");
  return 0;
}
#endif
