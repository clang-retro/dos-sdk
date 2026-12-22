/* Tests the resident process kernel: fills all the free DOS memory, which
 * would overwrite the kernel if it kept too little, then calls the install
 * check and the status function twice, 3 clock ticks apart. Prints
 * "cpu=C version=V ticks=N" with N the ticks that the kernel counted on
 * IRQ 0 between the two calls, or "no kernel". */
#include <dos.h>
#include <stdio.h>

#include "../../kernel/kernel.h"

/* Calls kernel function FN and returns the registers in OUT. */
static void call(unsigned fn, union REGS *out) {
  union REGS in;
  in.x.ax = KERNEL_MUX << 8 | fn;
  in.x.bx = in.x.cx = in.x.dx = 0;
  int86(0x2f, &in, out);
}

/* Returns the ticks that the kernel counted (KERNEL_STATUS). */
static unsigned long kernel_ticks(void) {
  union REGS r;
  call(KERNEL_STATUS, &r);
  return (unsigned long)r.x.cx << 16 | r.x.bx;
}

/* Fills the largest free DOS block with INT3 bytes, then frees it. */
static void fill_free_memory(void) {
  union REGS r;
  r.x.ax = 0x4800;
  r.x.bx = 0xffff;
  intdos(&r, &r);
  unsigned paras = r.x.bx;
  r.x.ax = 0x4800;
  intdos(&r, &r);
  if (r.x.cflag)
    return;
  unsigned seg = r.x.ax;
  for (unsigned i = 0; i < paras; i++) {
    unsigned char __far *p = MK_FP(seg + i, 0);
    for (unsigned j = 0; j < 16; j++)
      p[j] = 0xcc;
  }
  _dos_freemem(seg);
}

int main(void) {
  union REGS chk;
  call(KERNEL_CHECK, &chk);
  if (chk.h.al != 0xff || chk.x.bx != KERNEL_SIG) {
    printf("no kernel\n");
    return 1;
  }
  fill_free_memory();
  unsigned long t0 = kernel_ticks();
  /* Wait for 3 ticks of the BIOS clock, at most about 1 s of loops. */
  volatile unsigned long __far *clock = MK_FP(0x40, 0x6c);
  unsigned long c0 = *clock;
  for (unsigned long n = 0; *clock - c0 < 3 && n < 4000000UL; n++)
    ;
  unsigned long t1 = kernel_ticks();
  printf("cpu=%u version=%u.%u ticks=%lu\n", chk.x.cx, chk.h.dh, chk.h.dl,
         t1 - t0);
  return 0;
}
