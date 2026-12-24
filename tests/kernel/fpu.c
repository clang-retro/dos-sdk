/*
 * Tests the 8087 state on a task switch. The parent and the child run
 * long x87 loops at the same time, each with its own control word and
 * its own numbers on the x87 stack, so the timer stops each loop a number
 * of times. Each loop gives the correct sum only when the kernel keeps the
 * 8087 state of each process. Then the parent waits for the child with
 * another control word: the control word must be the same after the wait.
 *
 * Prints "ALL PASSED" when all checks pass, also when there is no 8087.
 */
#include <dos.h>
#include <stdio.h>
#include <sys/wait.h>
#include <unistd.h>

/* The inner loop count, and the outer loop count of each process. */
enum { INNER = 60000, OUTER = 12 };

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

/* The memory operands of the x87 code are in this struct, on the stack,
 * at the address in BX (EBX in 32-bit DOS). The compiler cannot give a
 * memory operand in the far data models. */
struct x87_io {
  long sum;              /* 0: the sum at the end of the loop */
  unsigned short cw;     /* 4: the control word to load */
  unsigned short cw_out; /* 6: the control word at the end */
  unsigned short step;   /* 8: 1 or 2 */
  unsigned short sw;     /* 10: the status word */
};
#ifdef __DPMI__
#define AT(n) #n "(%%ebx)"
#define IO_ADDR(p) ((unsigned long)(p))
#else
#define AT(n) "%%ss:" #n "(%%bx)"
#define IO_ADDR(p) ((unsigned)FP_OFF(p))
#endif

/*
 * Tells whether there is an 8087: without one, FNINIT and FNSTSW do
 * nothing.
 */
static int have_fpu(void) {
  struct x87_io io = {.sw = 0x5a5a};
  __asm__ volatile("fninit\n\tfnstsw " AT(10) : : "b"(IO_ADDR(&io)) : "memory");
  return (io.sw & 0xff) == 0;
}

/*
 * Adds STEP to a sum OUTER * INNER times on the x87 stack, with the
 * control word CW. The x87 keeps the sum, the step and the control word
 * for all the loop.
 *
 *   step    1 or 2
 *   cw      the control word for the loop
 *   cw_out  the control word at the end of the loop
 *
 * Returns the sum.
 */
static long x87_sum(int step, unsigned short cw, unsigned short *cw_out) {
  struct x87_io io = {.cw = cw, .step = (unsigned short)step};
  unsigned short outer = OUTER;
  __asm__ volatile("fninit\n\t"
                   "fldcw " AT(4) "\n\t"
                   "fld1\n\t"
                   "cmpw $1, " AT(8) "\n\t"
                   "je 1f\n\t"
                   "fadd %%st(0), %%st\n"
                   "1:\n\t"
                   "fldz\n"
                   "2:\n\t"
                   "movw %[inner], %%cx\n"
                   "3:\n\t"
                   "fadd %%st(1), %%st\n\t"
                   "decw %%cx\n\t"
                   "jnz 3b\n\t"
                   "decw %%dx\n\t"
                   "jnz 2b\n\t"
                   "fistpl " AT(0) "\n\t"
                   "fstp %%st(0)\n\t"
                   "fnstcw " AT(6) "\n\t"
                   "fwait"
                   : "+d"(outer)
                   : "b"(IO_ADDR(&io)), [inner] "i"(INNER)
                   : "cx", "cc", "memory");
  *cw_out = io.cw_out;
  return io.sum;
}

/*
 * Loads the control word CW.
 */
static void set_cw(unsigned short cw) {
  struct x87_io io = {.cw = cw};
  __asm__ volatile("fldcw " AT(4) : : "b"(IO_ADDR(&io)) : "memory");
}

/*
 * Returns the control word.
 */
static unsigned short get_cw(void) {
  struct x87_io io = {0};
  __asm__ volatile("fnstcw " AT(6) "\n\tfwait" : : "b"(IO_ADDR(&io)) : "memory");
  return io.cw_out;
}

int main(void) {
  if (!have_fpu()) {
    printf("no 8087: skipped\nALL PASSED\n");
    return 0;
  }
  /* The parent rounds to nearest, the child rounds toward zero; both
   * mask all exceptions. */
  const unsigned short cw_parent = 0x037f, cw_child = 0x0f7f;
  fflush(stdout);
  pid_t c = fork();
  if (c < 0) {
    perror("fork");
    return 1;
  }
  int step = c == 0 ? 2 : 1;
  unsigned short cw = c == 0 ? cw_child : cw_parent, cw_out = 0;
  long sum = x87_sum(step, cw, &cw_out);
  int ok = sum == (long)step * OUTER * INNER && (cw_out & 0x0f3f) == (cw & 0x0f3f);
  if (c == 0)
    _exit(ok ? 0 : 1);
  check("parent", ok);
  if (!ok)
    printf("parent: sum %ld, control word %04x\n", sum, cw_out);
  /* Round up while the parent waits: the child sets its own control word
   * when it runs. */
  const unsigned short cw_wait = 0x0b7f;
  set_cw(cw_wait);
  int st = -1;
  waitpid(c, &st, 0);
  cw_out = get_cw();
  check("wait", (cw_out & 0x0f3f) == (cw_wait & 0x0f3f));
  check("child", WIFEXITED(st) && WEXITSTATUS(st) == 0);
  if (!failed)
    printf("ALL PASSED\n");
  return failed;
}
