/*
 * KERNEL.COM: loads the DOS process kernel, shows its status, or unloads
 * it.
 *
 *   KERNEL       load the image for this CPU (KERNEL.086, KERNEL.286 or
 *                KERNEL.386, from the directory of KERNEL.COM)
 *   KERNEL /S    show the status of the resident kernel
 *   KERNEL /U    unload the resident kernel
 *
 * DOS runs only .COM, .EXE and .BAT files, so the images need this loader,
 * as the Windows kernels need WIN.COM.
 *
 * Exit codes: 0 done, 1 error, 2 no kernel is resident.
 */
#include <dos.h>
#include <process.h>
#include <stdio.h>
#include <string.h>

#include "kernel.h"

enum { INT_MUX = 0x2f };

/*
 * Finds the CPU class from the bits of the flags register that each CPU
 * lets a program change: an 8086 keeps bits 12 to 15 set, an 80286 in real
 * mode keeps them clear, and an 80386 or later lets them change.
 *
 * Returns 86, 286 or 386.
 */
static unsigned cpu_class(void) {
  unsigned high;
  __asm__ volatile("pushfw\n\t"
                   "popw %%ax\n\t"
                   "andw $0x0fff, %%ax\n\t"
                   "pushw %%ax\n\t"
                   "popfw\n\t"
                   "pushfw\n\t"
                   "popw %%ax\n\t"
                   "andw $0xf000, %%ax\n\t"
                   : "=a"(high));
  if (high == 0xf000)
    return 86;
  __asm__ volatile("pushfw\n\t"
                   "popw %%ax\n\t"
                   "orw $0xf000, %%ax\n\t"
                   "pushw %%ax\n\t"
                   "popfw\n\t"
                   "pushfw\n\t"
                   "popw %%ax\n\t"
                   "andw $0xf000, %%ax\n\t"
                   : "=a"(high));
  return high ? 386 : 286;
}

/*
 * Calls a function of the resident kernel.
 *
 *   fn   the function (enum kernel_function)
 *   out  the registers that the kernel returns
 */
static void call(unsigned fn, union REGS *out) {
  union REGS in;
  in.x.ax = KERNEL_MUX << 8 | fn;
  in.x.bx = in.x.cx = in.x.dx = 0;
  int86(INT_MUX, &in, out);
}

/*
 * Tells whether a kernel is resident.
 *
 *   out  the registers of the install check, for the CPU class (CX) and
 *        the version (DX)
 */
static int resident(union REGS *out) {
  call(KERNEL_CHECK, out);
  return out->h.al == 0xff && out->x.bx == KERNEL_SIG;
}

/*
 * Runs the kernel image for this CPU, from the directory of this program.
 *
 *   self  the path of this program (argv[0])
 *
 * Returns the exit code of the loader.
 */
static int load(const char *self) {
  char path[128];
  size_t n = strlen(self);
  if (n < 4 || n >= sizeof path) {
    fprintf(stderr, "kernel: cannot find the directory of KERNEL.COM\n");
    return 1;
  }
  /* Replace the extension .COM with the CPU class. */
  unsigned cpu = cpu_class();
  memcpy(path, self, n + 1);
  strcpy(path + n - 3, cpu == 86 ? "086" : cpu == 286 ? "286" : "386");
  int rc = spawnl(P_WAIT, path, path, (char *)0);
  if (rc < 0) {
    fprintf(stderr, "kernel: cannot run %s\n", path);
    return 1;
  }
  return rc ? 1 : 0;
}

/*
 * Shows the CPU class, the interface version, the timer ticks and the
 * memory of the resident kernel.
 */
static int status(void) {
  union REGS chk, st;
  if (!resident(&chk)) {
    printf("No kernel is resident.\n");
    return 2;
  }
  call(KERNEL_STATUS, &st);
  unsigned long ticks = (unsigned long)st.x.cx << 16 | st.x.bx;
  printf("KERNEL.%03u version %u.%u, PSP %04X, %lu ticks\n", chk.x.cx, chk.h.dh,
         chk.h.dl, st.x.dx, ticks);
  return 0;
}

/*
 * Unloads the resident kernel.
 */
static int unload(void) {
  union REGS r;
  if (!resident(&r)) {
    printf("No kernel is resident.\n");
    return 2;
  }
  call(KERNEL_UNLOAD, &r);
  if (r.x.cflag && r.x.ax == KERNEL_EAGAIN) {
    fprintf(stderr, "kernel: processes of a fork session still run; stop "
                    "them first\n");
    return 1;
  }
  if (r.x.cflag || r.x.ax == KERNEL_EBUSY) {
    fprintf(stderr, "kernel: another program hooked an interrupt after the "
                    "kernel; unload that program first\n");
    return 1;
  }
  printf("Kernel unloaded.\n");
  return 0;
}

int main(int argc, char **argv) {
  if (argc < 2) {
    union REGS r;
    if (resident(&r)) {
      printf("The kernel is already resident.\n");
      return 0;
    }
    return load(argv[0]);
  }
  const char *a = argv[1];
  if ((a[0] == '/' || a[0] == '-') && a[1] && !a[2]) {
    switch (a[1] | 0x20) {
    case 's':
      return status();
    case 'u':
      return unload();
    }
  }
  printf("Usage: KERNEL [/S | /U]\n"
         "  (none)  load the process kernel\n"
         "  /S      show its status\n"
         "  /U      unload it\n");
  return a[1] == '?' ? 0 : 1;
}
