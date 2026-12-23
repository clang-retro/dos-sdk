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
#define KERNEL_VERSION 0x0005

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
   * child has ended. Fails with KERNEL_ECHILD, or KERNEL_EINTR when a
   * signal came. */
  KERNEL_WAIT = 0x05,
  /* In: nothing. Gives the processor to the next process that can run.
   * Out: AX = 0. */
  KERNEL_YIELD = 0x06,
  /* In: nothing. Out: AX = the read handle, DX = the write handle of a
   * new pipe. A session starts if none runs. The handles are DOS handles
   * of the NUL device; the kernel serves INT 21h read, write, close and
   * force duplicate (functions 3Eh, 3Fh, 40h and 46h) on them. Fails
   * with KERNEL_EMFILE, KERNEL_EAGAIN (all KERNEL_PIPES pipes are in use)
   * or KERNEL_EBUSY. */
  KERNEL_PIPE = 0x07,
  /* In: ES:BX = the table of pending signals of the caller (one byte for
   * each signal number), CX:DX = its flag byte that tells that a byte of
   * the table is set. Out: AX = 0. To send a signal, the kernel sets
   * both bytes. A child of a fork keeps the addresses. */
  KERNEL_SIGINIT = 0x08,
  /* In: BX = a process ID; 0 for the group of the caller; -1 for all
   * processes but the caller; less than -1 for the process group -BX. CX
   * = the signal number, 0 for a check only. Out: AX = 0, DX = 1 when the
   * caller is one of the processes (the C library then delivers the
   * signal to itself), else 0. Fails with KERNEL_ESRCH or KERNEL_EINVAL.
   * SIGKILL ends a child at once. */
  KERNEL_KILL = 0x09,
  /* In: BX = a process ID (0 for the caller), CX = a process group ID (0
   * for the same as the process ID). Out: AX = 0. Fails with
   * KERNEL_ESRCH or KERNEL_EPERM. */
  KERNEL_SETPGID = 0x0a,
  /* In: BX = a process ID (0 for the caller). Out: AX = its process group
   * ID. Fails with KERNEL_ESRCH. */
  KERNEL_GETPGID = 0x0b,
  /* In: BX = 1 when the caller starts to run another program in place
   * of itself (exec), 0 when that program did not start. Out: AX = 0.
   * The program runs in the image of the caller (INT 21h 4B00h), and the
   * caller then ends with its exit code. While BX = 1, a signal that is
   * not quiet ends the process, as the default action of the new program
   * does. Outside a session, does nothing. */
  KERNEL_EXEC = 0x0c,
};

/* The options of KERNEL_WAIT (CX). */
#define KERNEL_WNOHANG 1

/* The time slice of a process, in timer ticks (about 55 ms each). */
#define KERNEL_SLICE 2

/* The number of pipes, and the bytes of the buffer of each pipe. */
#define KERNEL_PIPES 8
#define KERNEL_PIPE_SIZE 1024

/* The DOS error codes (AX with the carry flag set, after INT 21h) of a
 * read or a write on a pipe: no process can read the pipe, or a signal
 * came while the call waited. */
#define KERNEL_DOS_EPIPE 0x6d
#define KERNEL_DOS_EINTR 0xf0

/* The error codes (AX, with the carry flag set). */
enum kernel_error {
  KERNEL_EBUSY = 1,  /* an interrupt vector no longer points at the kernel */
  KERNEL_ENOXMS = 2, /* no XMS driver: the kernel cannot store images */
  KERNEL_ENOMEM = 3, /* not enough XMS memory for the image */
  KERNEL_EAGAIN = 4, /* the process table is full, or (unload) processes
                        run */
  KERNEL_ECHILD = 5, /* no child process matches */
  KERNEL_EINVAL = 6, /* not a function of this version, or a bad value */
  KERNEL_ESRCH = 7,  /* no process matches */
  KERNEL_EMFILE = 8, /* DOS has no free handle */
  KERNEL_EINTR = 9,  /* a signal came while the call waited */
  KERNEL_EPERM = 10, /* the process may not do this */
};

#endif
#endif
