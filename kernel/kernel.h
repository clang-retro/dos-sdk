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
#define KERNEL_VERSION 0x0001

/* The functions (AL on INT 2Fh). */
enum kernel_function {
  /* In: nothing. Out: AL = FFh, BX = KERNEL_SIG, CX = the CPU class of
   * the image (86, 286 or 386), DX = KERNEL_VERSION. */
  KERNEL_CHECK = 0x00,
  /* In: nothing. Out: AX = 0, CX:BX = the timer ticks (IRQ 0) counted
   * since the kernel was loaded, DX = the segment of the kernel's PSP. */
  KERNEL_STATUS = 0x01,
  /* In: nothing. Out: AX = 0 when the kernel is no longer resident, or
   * KERNEL_EBUSY when another program hooked an interrupt after it. */
  KERNEL_UNLOAD = 0x02,
};

/* The error codes (AX). */
enum kernel_error {
  KERNEL_EBUSY = 1, /* an interrupt vector no longer points at the kernel */
};

#endif
