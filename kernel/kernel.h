/*
 * The interface of the DOS process kernel (KERNEL.086, KERNEL.286 and
 * KERNEL.386, loaded by KERNEL.COM). A program calls the kernel through
 * the INT 2Fh multiplex interrupt: AH = KERNEL_MUX, AL = the function.
 * docs/dos/kernel.md describes each function.
 */
#ifndef KERNEL_H
#define KERNEL_H

/* The multiplex number of the kernel (AH on INT 2Fh). */
#define KERNEL_MUX 0xcb

/* The signature that the install check returns in BX ("CR"). */
#define KERNEL_SIG 0x4352

/* The interface version that the install check returns in DX:
 * major in DH, minor in DL. */
#define KERNEL_VERSION 0x0003

/* The bytes of the kernel stack. */
#define KERNEL_STACK_SIZE 2048

#ifndef __ASSEMBLER__

/* The functions (AL on INT 2Fh). A function that fails sets the carry
 * flag and returns an enum kernel_error in AX. */
enum kernel_function {
  /* In: nothing. Out: AL = FFh, BX = KERNEL_SIG, CX = the CPU class of
   * the image (86, 286 or 386), DX = KERNEL_VERSION. */
  KERNEL_CHECK = 0x00,
  /* In: nothing. Out: AX = 0, CX:BX = the timer ticks (IRQ 0) counted
   * since the kernel was loaded, DX = the segment of the kernel's PSP. */
  KERNEL_STATUS = 0x01,
  /* In: nothing. Out: AX = 0 when the kernel is no longer resident.
   * Fails with KERNEL_EBUSY when another program hooked an interrupt
   * after the kernel, or with KERNEL_EAGAIN when processes run. */
  KERNEL_UNLOAD = 0x02,
  /* In: BX = the process ID of the caller. Out: in the parent, AX = the
   * process ID of the child; in the child, AX = 0 and BX = its own
   * process ID. Fails with KERNEL_ENOXMS, KERNEL_ENOMEM or
   * KERNEL_EAGAIN. */
  KERNEL_FORK = 0x03,
  /* In: BX = the exit status (a wait status, as WEXITSTATUS reads it).
   * A child process ends and does not return. The first process of a
   * session (the program that called fork first) returns AX = 0: the
   * kernel ends the processes that remain, and the program then exits
   * through DOS. A program without children returns AX = 0. */
  KERNEL_EXIT = 0x04,
  /* In: BX = the process ID to wait for, or -1 for any child; CX = the
   * options (KERNEL_WNOHANG). Out: AX = the process ID of the child that
   * ended, DX = its wait status; or AX = 0 with KERNEL_WNOHANG when no
   * child has ended. Fails with KERNEL_ECHILD. */
  KERNEL_WAIT = 0x05,
  /* In: nothing. Gives the processor to the next process that can run.
   * Out: AX = 0. */
  KERNEL_YIELD = 0x06,
};

/* The options of KERNEL_WAIT (CX). */
#define KERNEL_WNOHANG 1

/* The time slice of a process, in timer ticks (about 55 ms each). */
#define KERNEL_SLICE 2

/* The error codes (AX, with the carry flag set). */
enum kernel_error {
  KERNEL_EBUSY = 1,  /* an interrupt vector no longer points at the kernel */
  KERNEL_ENOXMS = 2, /* no XMS driver: the kernel cannot store images */
  KERNEL_ENOMEM = 3, /* not enough XMS memory for the image */
  KERNEL_EAGAIN = 4, /* the process table is full, or (unload) processes
                        run */
  KERNEL_ECHILD = 5, /* no child process matches */
  KERNEL_EINVAL = 6, /* not a function of this version */
};

#endif
#endif
