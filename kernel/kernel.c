/*
 * The resident DOS process kernel. One source makes the three images:
 * KERNEL.086, KERNEL.286 and KERNEL.386 (KERNEL_CPU = 86, 286 or 386).
 * KERNEL.COM picks the image for the CPU and runs it; the image hooks its
 * interrupts and stays resident.
 *
 * entry.S receives the kernel calls (INT 2Fh, AH = KERNEL_MUX) and calls
 * kernel_dispatch() on the kernel stack. It also receives IRQ 0 and calls
 * proc_tick(), which switches processes when a time slice ends, INT 28h,
 * where proc_idle() switches while DOS waits for a key, and the
 * INT 21h calls that kernel_dos() can answer. proc.c has the process
 * calls and the signals, pipe.c the pipes and xms.c the memory images
 * and the contexts (8087 and DOS state).
 * docs/dos/kernel.md describes the interface.
 */
#include <dos.h>
#include <unistd.h>

#include "proc.h"

#ifndef KERNEL_CPU
#error "define KERNEL_CPU (86, 286 or 386)"
#endif

/* The interrupts that the kernel hooks. */
enum { INT_TIMER = 0x08, INT_DOS = 0x21, INT_IDLE = 0x28, INT_MUX = 0x2f };

typedef void(__interrupt __far *vector)();

/* Shared with entry.S: the previous INT 2Fh handler, the frame of the
 * current call, and the kernel stack. */
vector old_mux;
uint16_t cur_ss, cur_sp;
char kernel_stack[KERNEL_STACK_SIZE];

/* Shared with entry.S: the previous IRQ 0 and INT 21h handlers, and the
 * ticks counted since the kernel loaded. */
vector old_timer, old_dos;

/* Shared with entry.S: the previous INT 28h handler. */
vector old_idle;
volatile unsigned long ticks;

/* The entries in entry.S. */
void __interrupt __far mux_entry(void);
void __interrupt __far timer_entry(void);
void __interrupt __far dos_entry(void);
void __interrupt __far idle_entry(void);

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
 * Restores the vectors that the kernel hooked and frees its memory. The
 * code stays in memory until the caller returns, because DOS does not
 * clear a block that it frees.
 *
 * Returns 0, KERNEL_EAGAIN when the processes of a session still run, or
 * KERNEL_EBUSY when a vector no longer points at the kernel (another
 * resident program hooked it later). On an error nothing changes.
 */
static int unload(void) {
  if (proc_active())
    return KERNEL_EAGAIN;
  if (_dos_getvect(INT_TIMER) != timer_entry ||
      _dos_getvect(INT_DOS) != dos_entry ||
      _dos_getvect(INT_MUX) != mux_entry ||
      _dos_getvect(INT_IDLE) != idle_entry)
    return KERNEL_EBUSY;
  _dos_setvect(INT_TIMER, old_timer);
  _dos_setvect(INT_IDLE, old_idle);
  _dos_setvect(INT_DOS, old_dos);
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
 * Answers the kernel call in the frame cur_ss:cur_sp (struct frame).
 * Called by entry.S on the kernel stack.
 */
void kernel_dispatch(void) {
  struct frame __far *f = cur_frame();
  switch (f->ax & 0xff) {
  case KERNEL_CHECK:
    f->ax = (f->ax & 0xff00) | 0xff;
    f->bx = KERNEL_SIG;
    f->cx = KERNEL_CPU;
    f->dx = KERNEL_VERSION;
    break;
  case KERNEL_STATUS: {
    /* Read the 32-bit count with interrupts off: IRQ 0 changes it. */
    _disable();
    unsigned long t = ticks;
    _enable();
    ret_ok(0);
    f->bx = (uint16_t)t;
    f->cx = (uint16_t)(t >> 16);
    f->dx = _psp;
    break;
  }
  case KERNEL_UNLOAD: {
    int err = unload();
    if (err)
      ret_err(err);
    else
      ret_ok(0);
    break;
  }
  case KERNEL_FORK:
    proc_fork();
    break;
  case KERNEL_EXIT:
    proc_exit();
    break;
  case KERNEL_WAIT:
    proc_wait();
    break;
  case KERNEL_YIELD:
    proc_yield();
    break;
  case KERNEL_PIPE:
    pipe_create();
    break;
  case KERNEL_SIGINIT:
    proc_sigint();
    break;
  case KERNEL_KILL:
    proc_kill();
    break;
  case KERNEL_SETPGID:
    proc_setpgid();
    break;
  case KERNEL_GETPGID:
    proc_getpgid();
    break;
  case KERNEL_EXEC:
    proc_exec();
    break;
  default:
    ret_err(KERNEL_EINVAL);
    break;
  }
}

/*
 * Answers the INT 21h call in the frame cur_ss:cur_sp, when it is one
 * that the kernel serves for a process of the session: the pipe calls
 * (pipe.c) and the end of a child (function 4Ch). Called by entry.S on
 * the kernel stack, for functions 3Eh to 40h, 46h and 4Ch only.
 *
 * Returns 1 when the kernel answered the call, 0 to pass it to DOS.
 */
int kernel_dos(void) {
  if (!proc_in_session())
    return 0;
  if ((cur_frame()->ax >> 8) == 0x4c)
    return proc_dos_exit();
  return pipe_dos();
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
  if (!xms_init())
    say("No XMS driver: fork is not available.\n");
  proc_init();
  old_timer = _dos_getvect(INT_TIMER);
  old_mux = _dos_getvect(INT_MUX);
  old_dos = _dos_getvect(INT_DOS);
  old_idle = _dos_getvect(INT_IDLE);
  _dos_setvect(INT_MUX, mux_entry);
  _dos_setvect(INT_TIMER, timer_entry);
  _dos_setvect(INT_DOS, dos_entry);
  _dos_setvect(INT_IDLE, idle_entry);
  say("Kernel resident.\n");
  /* Close the standard handles: a resident program keeps its handles
   * open, and a file that they point at (a redirection) stays open. */
  for (int h = 0; h < 5; h++)
    close(h);
  _dos_keep(0, 0);
}
