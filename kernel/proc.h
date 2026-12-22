/*
 * The internal interface of the kernel: the register frame of a call, the
 * process table and the memory images.
 */
#ifndef PROC_H
#define PROC_H

#include <dos.h>
#include <stdint.h>

#include "kernel.h"

/* The registers that entry.S saves on the caller's stack, lowest address
 * first, then the return address and the flags of the INT. */
struct frame {
  uint16_t es, ds, di, si, bp, bx, dx, cx, ax, ip, cs, flags;
};

/* The states of a process table entry. */
enum proc_state {
  PROC_FREE,    /* the entry is not in use */
  PROC_RUN,     /* the process runs: its image is in memory */
  PROC_READY,   /* the process can run: its image is in XMS */
  PROC_WAIT,    /* the process waits for a child (KERNEL_WAIT) */
  PROC_ZOMBIE,  /* the process ended; its parent did not wait for it yet */
};

/* One process. */
struct proc {
  uint8_t state;      /* enum proc_state */
  int pid, ppid;      /* process ID and parent process ID */
  int status;         /* wait status, when the process is a zombie */
  int wait_pid;       /* the child that a waiting process waits for, or -1 */
  uint8_t waking;     /* a child that it waited for ended: complete its
                         KERNEL_WAIT when it runs again */
  uint16_t ss, sp;    /* the frame of its last kernel call */
  uint16_t dta_seg, dta_off; /* its disk transfer address */
  uint16_t xms;       /* XMS handle of its image, or 0 */
  uint16_t xms_kb;    /* size of that handle in KiB */
  uint16_t paras;     /* paragraphs of the image in that handle */
};

/* The most processes of a session, the first process included. */
#define PROC_MAX 16

/* The frame of the call that the kernel answers: entry.S sets it, and the
 * dispatcher changes it to return to another process. */
extern uint16_t cur_ss, cur_sp;

/* Returns the frame of the current call. */
static inline struct frame __far *cur_frame(void) {
  return (struct frame __far *)MK_FP(cur_ss, cur_sp);
}

/* Sets the return value of the current call: AX = VALUE, and the carry
 * flag clear. */
static inline void ret_ok(uint16_t value) {
  struct frame __far *f = cur_frame();
  f->ax = value;
  f->flags &= ~1u;
}

/* Sets an error as the return value of the current call: AX = ERR, and
 * the carry flag set. */
static inline void ret_err(enum kernel_error err) {
  struct frame __far *f = cur_frame();
  f->ax = err;
  f->flags |= 1u;
}

/* xms.c: the memory images. */
int xms_init(void);
uint16_t image_paras(uint16_t base);
int image_save(struct proc *p, uint16_t base);
void image_load(const struct proc *p, uint16_t base);
void image_free(struct proc *p);
int image_read(const struct proc *p, uint16_t base, uint16_t seg,
               uint16_t off, void *buf, uint16_t len);

/* proc.c: the process calls. */
int proc_init(void);
int proc_active(void);
void proc_tick(void);
void proc_fork(void);
void proc_exit(void);
void proc_wait(void);
void proc_yield(void);

#endif
