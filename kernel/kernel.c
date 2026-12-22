/*
 * The resident DOS process kernel. One source makes the three images:
 * KERNEL.086, KERNEL.286 and KERNEL.386 (KERNEL_CPU = 86, 286 or 386).
 * KERNEL.COM picks the image for the CPU and runs it; the image hooks its
 * interrupts and stays resident.
 *
 * This is milestone 1 of docs/dos/kernel.md: the kernel answers the
 * install check, counts the timer ticks (IRQ 0) and can unload itself.
 * The process table, the scheduler and the image swap come later.
 */
#include <dos.h>
#include <i86.h>
#include <unistd.h>

#include "kernel.h"

#ifndef KERNEL_CPU
#error "define KERNEL_CPU (86, 286 or 386)"
#endif

/* The interrupts that the kernel hooks. */
enum { INT_TIMER = 0x08, INT_MUX = 0x2f };

typedef void(__interrupt __far *vector)();

static vector old_timer, old_mux;
static volatile unsigned long ticks;

static void __interrupt __far on_mux(union INTPACK r);

/*
 * Writes the string S to standard output.
 *
 *   s  the text, ended by a zero byte
 */
static void say(const char *s) {
  const char *e = s;
  while (*e)
    e++;
  write(1, s, (unsigned)(e - s));
}

/*
 * The IRQ 0 handler: counts the tick, then calls the previous handler,
 * which updates the BIOS clock and sends the end of interrupt.
 */
static void __interrupt __far on_timer(void) {
  ticks++;
  _chain_intr(old_timer);
}

/*
 * Restores the vectors that the kernel hooked and frees its memory. The
 * code stays in memory until the caller returns, because DOS does not
 * clear a block that it frees.
 *
 * Returns 0, or KERNEL_EBUSY when a vector no longer points at the kernel
 * (another resident program hooked it later); then nothing changes.
 */
static unsigned unload(void) {
  if (_dos_getvect(INT_TIMER) != (vector)on_timer ||
      _dos_getvect(INT_MUX) != (vector)on_mux)
    return KERNEL_EBUSY;
  _dos_setvect(INT_TIMER, old_timer);
  _dos_setvect(INT_MUX, old_mux);
  /* The environment block (PSP:2Ch), then the program block. */
  unsigned __far *env = MK_FP(_psp, 0x2c);
  if (*env) {
    _dos_freemem(*env);
    *env = 0;
  }
  _dos_freemem(_psp);
  return 0;
}

/*
 * The INT 2Fh handler: answers the functions of kernel.h when AH is
 * KERNEL_MUX, and passes every other call to the previous handler.
 *
 *   r  the registers of the caller, which the handler changes to return
 *      values
 */
static void __interrupt __far on_mux(union INTPACK r) {
  if (r.h.ah != KERNEL_MUX)
    _chain_intr(old_mux);
  switch (r.h.al) {
  case KERNEL_CHECK:
    r.h.al = 0xff;
    r.w.bx = KERNEL_SIG;
    r.w.cx = KERNEL_CPU;
    r.w.dx = KERNEL_VERSION;
    break;
  case KERNEL_STATUS: {
    /* Read the 32-bit count with interrupts off: IRQ 0 changes it. */
    _disable();
    unsigned long t = ticks;
    _enable();
    r.w.ax = 0;
    r.w.bx = (unsigned)t;
    r.w.cx = (unsigned)(t >> 16);
    r.w.dx = _psp;
    break;
  }
  case KERNEL_UNLOAD:
    r.w.ax = unload();
    break;
  default:
    r.w.ax = 0xffff; /* not a function of this version */
    break;
  }
}

/*
 * Hooks the interrupts and stays resident. Fails when a kernel is
 * already resident.
 */
int main(void) {
  union REGS in, out;
  in.x.ax = KERNEL_MUX << 8 | KERNEL_CHECK;
  int86(INT_MUX, &in, &out);
  if (out.h.al == 0xff && out.x.bx == KERNEL_SIG) {
    say("The kernel is already resident.\n");
    return 1;
  }
  old_timer = _dos_getvect(INT_TIMER);
  old_mux = _dos_getvect(INT_MUX);
  _dos_setvect(INT_MUX, (vector)on_mux);
  _dos_setvect(INT_TIMER, (vector)on_timer);
  say("Kernel resident.\n");
  /* Close the standard handles: a resident program keeps its handles
   * open, and a file that they point at (a redirection) stays open. */
  for (int h = 0; h < 5; h++)
    close(h);
  _dos_keep(0, 0);
}
