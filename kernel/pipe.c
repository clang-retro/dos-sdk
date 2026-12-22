/*
 * The pipes of the process kernel.
 *
 * A pipe has two DOS handles of the NUL device: one for each end. The
 * kernel knows an end by the system file table (SFT) entry of its handle,
 * so dup, dup2, fork and the inherited handles of DOS all work on pipes.
 * The INT 21h entry (entry.S) sends read, write, close and force
 * duplicate (functions 3Fh, 40h, 3Eh and 46h) on these handles here; the
 * kernel moves the bytes through a ring buffer of KERNEL_PIPE_SIZE bytes.
 *
 * A read of an empty pipe, or a write to a full one, waits: the process
 * goes to PROC_BLOCK, and its INT 21h runs again when it continues. An end
 * closes when no process has a handle to it: the kernel counts the
 * handles in the job file table of the running process, and keeps a count
 * for each process that does not run (struct proc, refs).
 */
#include <dos.h>
#include <signal.h>
#include <stdint.h>
#include <string.h>

#include "proc.h"

struct pipe {
  uint8_t used;
  uint8_t sft[2];  /* the SFT entry of each end (0 read, 1 write) */
  uint8_t open[2]; /* the end has handles */
  uint16_t head;   /* the offset of the first byte to read */
  uint16_t count;  /* the bytes in the buffer */
  uint8_t buf[KERNEL_PIPE_SIZE];
};

static struct pipe pipes[KERNEL_PIPES];

/*
 * Finds the open pipe end of handle H of the running process.
 *
 * Returns the pipe number times 2 plus the end, or -1 when H is not a
 * pipe end.
 */
static int handle_end(uint16_t h) {
  uint16_t n;
  uint8_t __far *t = proc_jft(&n);
  if (h >= n || t[h] == 0xff)
    return -1;
  for (int i = 0; i < KERNEL_PIPES; i++)
    for (int e = 0; e < 2; e++)
      if (pipes[i].used && pipes[i].open[e] && pipes[i].sft[e] == t[h])
        return i * 2 + e;
  return -1;
}

/*
 * Counts the handles to end E of pipe I: those of the running process,
 * and those that the other processes had when they stopped.
 */
static unsigned handles(int i, int e) {
  uint16_t n;
  uint8_t __far *t = proc_jft(&n);
  unsigned c = 0;
  for (uint16_t h = 0; h < n; h++)
    c += t[h] == pipes[i].sft[e];
  for (int k = 0; k < PROC_MAX; k++) {
    const struct proc *p = &procs[k];
    if (p != cur && p->state != PROC_FREE && p->state != PROC_ZOMBIE)
      c += p->refs[i][e];
  }
  return c;
}

/*
 * Counts the handles of the running program to each pipe end into the
 * record of process P: the running process before it stops, or a new
 * child, which has the same handles.
 */
void pipe_count(struct proc *p) {
  uint16_t n;
  uint8_t __far *t = proc_jft(&n);
  memset(p->refs, 0, sizeof p->refs);
  for (int i = 0; i < KERNEL_PIPES; i++)
    for (int e = 0; e < 2; e++)
      if (pipes[i].used && pipes[i].open[e])
        for (uint16_t h = 0; h < n; h++)
          p->refs[i][e] += t[h] == pipes[i].sft[e];
}

/*
 * Closes the pipe ends that no process has a handle to, and frees the
 * pipes with two closed ends.
 */
void pipe_collect(void) {
  for (int i = 0; i < KERNEL_PIPES; i++) {
    struct pipe *q = &pipes[i];
    if (!q->used)
      continue;
    for (int e = 0; e < 2; e++)
      if (q->open[e] && handles(i, e) == 0)
        q->open[e] = 0;
    if (!q->open[0] && !q->open[1])
      q->used = 0;
  }
}

/* Frees all the pipes, when the session ends. */
void pipe_reset(void) { memset(pipes, 0, sizeof pipes); }

/*
 * Tells whether process P, which waits for a pipe (PROC_BLOCK), can
 * continue: there are bytes to read or no writer, or there is space to
 * write or no reader.
 */
int pipe_ready(const struct proc *p) {
  const struct pipe *q = &pipes[p->pipe];
  if (p->end == 0)
    return q->count || !q->open[1];
  return q->count < KERNEL_PIPE_SIZE || !q->open[0];
}

/*
 * Opens the NUL device for reading and writing (INT 21h 3D02h).
 *
 *   h  the new handle
 *
 * Returns 0, or 1 when DOS has no free handle.
 */
static int open_nul(uint16_t *h) {
  static const char nul[] = "NUL";
  union REGS r;
  struct SREGS s;
  segread(&s);
  r.x.ax = 0x3d02;
  r.x.dx = (uint16_t)nul;
  intdosx(&r, &r, &s);
  *h = r.x.ax;
  return r.x.cflag != 0;
}

/* KERNEL_PIPE: see kernel.h. */
void pipe_create(void) {
  int err = proc_session();
  if (err) {
    ret_err(err);
    return;
  }
  struct pipe *q = 0;
  for (int i = 0; i < KERNEL_PIPES && !q; i++)
    if (!pipes[i].used)
      q = &pipes[i];
  if (!q) {
    ret_err(KERNEL_EAGAIN);
    return;
  }
  uint16_t h[2];
  if (open_nul(&h[0])) {
    ret_err(KERNEL_EMFILE);
    return;
  }
  if (open_nul(&h[1])) {
    union REGS r;
    r.h.ah = 0x3e;
    r.x.bx = h[0];
    intdos(&r, &r);
    ret_err(KERNEL_EMFILE);
    return;
  }
  uint16_t n;
  uint8_t __far *t = proc_jft(&n);
  *q = (struct pipe){.used = 1,
                     .sft = {t[h[0]], t[h[1]]},
                     .open = {1, 1}};
  ret_ok(h[0]);
  cur_frame()->dx = h[1];
}

/*
 * Makes the INT 21h call of the running process wait for end E of pipe
 * I: the call runs again when the process continues. When no other
 * process can run, it runs again at once.
 *
 * Returns 1, the value of pipe_dos for a call that the kernel answered.
 */
static int block(int i, int e) {
  struct frame __far *f = cur_frame();
  const uint8_t __far *code = MK_FP(f->cs, f->ip - 2);
  if (code[0] != 0xcd || code[1] != 0x21) {
    /* Not an INT 21h instruction (a far call to the handler): the call
     * cannot run again. */
    ret_err(KERNEL_DOS_EINTR);
    return 1;
  }
  f->ip -= 2;
  cur->pipe = (uint8_t)i;
  cur->end = (uint8_t)e;
  proc_block();
  return 1;
}

/*
 * Reads from pipe I into the buffer of the call (INT 21h 3Fh): at most CX
 * bytes, at DS:DX.
 */
static int pipe_read(int i) {
  struct frame __far *f = cur_frame();
  struct pipe *q = &pipes[i];
  if (f->cx == 0) {
    ret_ok(0);
    return 1;
  }
  if (q->count == 0) {
    if (!q->open[1]) {
      ret_ok(0); /* the end of the data: no process can write */
      return 1;
    }
    return block(i, 0);
  }
  uint16_t n = f->cx < q->count ? f->cx : q->count;
  uint8_t __far *dst = MK_FP(f->ds, f->dx);
  for (uint16_t k = 0; k < n; k++) {
    dst[k] = q->buf[q->head];
    q->head = (q->head + 1) % KERNEL_PIPE_SIZE;
  }
  q->count -= n;
  ret_ok(n);
  return 1;
}

/*
 * Writes the buffer of the call (INT 21h 40h: CX bytes at DS:DX) to pipe
 * I. A write of more bytes than there is space for writes some, moves
 * DS:DX and CX past them, and waits; cur->done keeps the bytes written.
 */
static int pipe_write(int i) {
  struct frame __far *f = cur_frame();
  struct pipe *q = &pipes[i];
  if (!q->open[0]) {
    /* No process can read: SIGPIPE, and the error EPIPE. */
    uint16_t done = cur->done;
    cur->done = 0;
    if (cur->sig_seg) {
      *(uint8_t __far *)MK_FP(cur->sig_seg, cur->sig_off + SIGPIPE) = 1;
      *(uint8_t __far *)MK_FP(cur->chk_seg, cur->chk_off) = 1;
    }
    if (done) {
      f->dx -= done;
      f->cx += done;
      ret_ok(done);
    } else {
      ret_err(KERNEL_DOS_EPIPE);
    }
    return 1;
  }
  uint16_t space = KERNEL_PIPE_SIZE - q->count;
  uint16_t n = f->cx < space ? f->cx : space;
  const uint8_t __far *src = MK_FP(f->ds, f->dx);
  uint16_t tail = (q->head + q->count) % KERNEL_PIPE_SIZE;
  for (uint16_t k = 0; k < n; k++) {
    q->buf[tail] = src[k];
    tail = (tail + 1) % KERNEL_PIPE_SIZE;
  }
  q->count += n;
  if (n == f->cx) {
    /* All written: give back the registers of the first call. */
    uint16_t done = cur->done + n;
    f->dx -= cur->done;
    f->cx += cur->done;
    cur->done = 0;
    ret_ok(done);
    return 1;
  }
  f->dx += n;
  f->cx -= n;
  cur->done += n;
  return block(i, 1);
}

/*
 * Runs a close (INT 21h 3Eh) or a force duplicate (46h) of the running
 * process through DOS, then closes the pipe ends that lost their last
 * handle.
 */
static int pipe_handle_call(void) {
  struct frame __far *f = cur_frame();
  union REGS r;
  r.x.ax = f->ax;
  r.x.bx = f->bx;
  r.x.cx = f->cx;
  intdos(&r, &r);
  if (r.x.cflag)
    ret_err(r.x.ax);
  else
    ret_ok(r.x.ax);
  pipe_collect();
  return 1;
}

/*
 * Answers an INT 21h call of a process of the session that reads,
 * writes, closes or duplicates a pipe handle (function in AH, handle in
 * BX, and for 46h the second handle in CX).
 *
 * Returns 1 when the kernel answered the call, 0 to pass it to DOS.
 */
int pipe_dos(void) {
  struct frame __far *f = cur_frame();
  uint8_t ah = f->ax >> 8;
  int pe = handle_end(f->bx);
  switch (ah) {
  case 0x3e:
    return pe < 0 ? 0 : pipe_handle_call();
  case 0x46:
    return pe < 0 && handle_end(f->cx) < 0 ? 0 : pipe_handle_call();
  case 0x3f:
  case 0x40:
    if (pe < 0)
      return 0;
    if ((pe & 1) != (ah == 0x40)) {
      ret_err(0x05); /* access denied: the wrong end */
      return 1;
    }
    return ah == 0x3f ? pipe_read(pe >> 1) : pipe_write(pe >> 1);
  }
  return 0;
}
