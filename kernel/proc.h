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
  PROC_BLOCK,   /* the process waits to read or write a pipe */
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
  int pgid;           /* process group ID */
  uint8_t intr;       /* a signal came while it waited (PROC_WAIT or
                         PROC_BLOCK): end the wait with an error */
  uint8_t pipe, end;  /* the pipe and the end (0 read, 1 write) that a
                         PROC_BLOCK process waits for */
  uint16_t done;      /* the bytes that a blocked write wrote already */
  /* The handles of the process to each pipe end, counted when the
   * process stopped running. */
  uint8_t refs[KERNEL_PIPES][2];
  /* The pending signal table and its flag in the image (KERNEL_SIGINIT);
   * sig_seg is 0 before that call. */
  uint16_t sig_seg, sig_off, chk_seg, chk_off;
  /* The current PSP of DOS when the process stopped: the first program
   * of the session, or a program that the process started (INT 21h
   * 4B00h) and that runs in its image. */
  uint16_t psp;
  /* The vectors of INT 22h, 23h and 24h when the process stopped. DOS
   * sets them for each program, and they point into the image. */
  uint32_t vec[3];
  /* The process runs a program in place of itself (KERNEL_EXEC). */
  uint8_t exec;
  /* The critical error flag and InDOS when the process stopped; the rest
   * of its DOS swappable data area is in its XMS block (xms.c). */
  uint8_t dos_flags[2];
};

/* The most processes of a session, the first process included. */
#define PROC_MAX 16

/* The frame of the call that the kernel answers: entry.S sets it, and the
 * dispatcher changes it to return to another process. */
extern uint16_t cur_ss, cur_sp;

/* The process table and the running process (a null pointer when no
 * session runs), in proc.c. */
extern struct proc procs[PROC_MAX];
extern struct proc *cur;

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
static inline void ret_err(uint16_t err) {
  struct frame __far *f = cur_frame();
  f->ax = err;
  f->flags |= 1u;
}

/* xms.c: the memory images and the contexts. */
int xms_init(void);
void ctx_init(uint16_t dos);
int ctx_sda(void);
void ctx_busy(void);
void ctx_load(const struct proc *p);
uint16_t image_paras(uint16_t base);
int image_save(struct proc *p, uint16_t base);
void image_load(const struct proc *p, uint16_t base);
void image_free(struct proc *p);
int image_read(const struct proc *p, uint16_t base, uint16_t seg,
               uint16_t off, void *buf, uint16_t len);
int image_write(const struct proc *p, uint16_t base, uint16_t seg,
                uint16_t off, const void *buf, uint16_t len);

/* proc.c: the process calls. */
int proc_init(void);
uint8_t __far *proc_jft(uint16_t *count);
uint8_t __far *proc_cur_jft(uint16_t *count);
unsigned proc_sft_refs(uint8_t sft);
int proc_block(void);
int proc_dos_exit(void);
int proc_in_session(void);
int proc_session(void);
void proc_kill(void);
void proc_setpgid(void);
void proc_getpgid(void);
void proc_sigint(void);
void proc_exec(void);
int proc_active(void);
void proc_tick(void);
void proc_idle(void);
void proc_fork(void);
void proc_exit(void);
void proc_wait(void);
void proc_yield(void);

/* pipe.c: the pipes. */
void pipe_create(void);
int pipe_dos(void);
int pipe_ready(const struct proc *p);
void pipe_count(struct proc *p);
void pipe_collect(void);
void pipe_reset(void);

#endif
