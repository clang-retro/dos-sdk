/*
 * A plain DOS program for the exec test (exec.c): it does not use the
 * process kernel. The first argument selects the work:
 *
 *   exit N   exits with code N
 *   spin N   runs for N timer ticks without DOS calls, then exits with 7
 *   count    reads standard input to its end, then exits with the number
 *            of bytes divided by 100
 *   echo S   writes S to standard output, then exits with 0
 */
#include <dos.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/*
 * Waits for N timer ticks in a busy loop that reads the BIOS tick count
 * (0040:006Ch) and does not call DOS.
 *
 *   n  the number of ticks
 */
static void spin(unsigned n) {
  volatile unsigned __far *bios_ticks = MK_FP(0x40, 0x6c);
  unsigned start = *bios_ticks;
  while ((unsigned)(*bios_ticks - start) < n)
    ;
}

/*
 * Does the work that the first argument selects (see the top of the
 * file).
 *
 * Returns the exit code.
 */
int main(int argc, char **argv) {
  const char *op = argc > 1 ? argv[1] : "";
  if (!strcmp(op, "exit") && argc > 2)
    return atoi(argv[2]);
  if (!strcmp(op, "spin") && argc > 2) {
    spin((unsigned)atoi(argv[2]));
    return 7;
  }
  if (!strcmp(op, "count")) {
    char b[200];
    long n = 0;
    int r;
    while ((r = read(0, b, sizeof b)) > 0)
      n += r;
    return (int)(n / 100);
  }
  if (!strcmp(op, "echo") && argc > 2) {
    write(1, argv[2], strlen(argv[2]));
    return 0;
  }
  return 99;
}
