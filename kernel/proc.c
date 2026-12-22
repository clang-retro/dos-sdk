/*
 * The process table and the process calls: fork, exit, wait and yield.
 *
 * A session starts when a program calls fork for the first time; that
 * program is the first process of the session. Its children use the same
 * memory addresses and the same DOS process (PSP): the kernel keeps the
 * image of each process that does not run in XMS (xms.c) and swaps images
 * when it gives the processor to another process. Processes switch only
 * when the running one waits, yields or ends (milestone 2 of
 * docs/dos/kernel.md).
 */
#include <dos.h>
#include <stdint.h>

#include "proc.h"

static struct proc procs[PROC_MAX];
static struct proc *cur;      /* the running process, or a null pointer
                                 when there is no session */
static uint16_t root_psp;     /* the PSP of the first process */
static int next_pid = 2;
/* The DOS busy flags: InDOS, and the critical error flag (DOS 3.1 and
 * later, else a null pointer). */
static volatile uint8_t __far *in_dos;
static volatile uint8_t __far *crit_err;
/* The timer ticks that remain in the time slice of the running process. */
static uint8_t slice = KERNEL_SLICE;

/* The first and the last process IDs of the children. The IDs are below
 * the lowest PSP segment, so they are never the PID of a DOS program
 * (getpid returns the PSP segment). */
enum { PID_FIRST = 2, PID_LAST = 0x5f };

/* Returns the segment of the MCB where the images start. */
static uint16_t image_base(void) { return root_psp - 1; }

/*
 * Returns the segment of the current PSP (INT 21h 62h).
 */
static uint16_t current_psp(void) {
  union REGS r;
  r.h.ah = 0x62;
  intdos(&r, &r);
  return r.x.bx;
}

/*
 * Saves the disk transfer address of DOS in process P.
 */
static void dta_save(struct proc *p) {
  union REGS r;
  struct SREGS s;
  r.h.ah = 0x2f;
  segread(&s);
  intdosx(&r, &r, &s);
  p->dta_seg = s.es;
  p->dta_off = r.x.bx;
}

/*
 * Sets the disk transfer address of DOS to that of process P.
 */
static void dta_load(const struct proc *p) {
  union REGS r;
  struct SREGS s;
  segread(&s);
  r.h.ah = 0x1a;
  r.x.dx = p->dta_off;
  s.ds = p->dta_seg;
  intdosx(&r, &r, &s);
}

/*
 * Finds the job file table (JFT) of the program in memory: the table that
 * maps the handles of the program to entries of the system file table
 * (SFT), 0FFh for a closed handle.
 *
 *   count  the number of handles in the table
 *
 * Returns the table.
 */
static uint8_t __far *jft(uint16_t *count) {
  *count = *(uint16_t __far *)MK_FP(root_psp, 0x32);
  return *(uint8_t __far *__far *)MK_FP(root_psp, 0x34);
}

/*
 * Closes handle H of the program in memory (INT 21h 3Eh).
 */
static void dos_close(uint16_t h) {
  union REGS r;
  r.h.ah = 0x3e;
  r.x.bx = h;
  intdos(&r, &r);
}

/*
 * Takes one reference away from SFT entry SFT: puts it in a closed handle
 * of the program in memory and closes that handle. The handles of the
 * program do not change.
 */
static void sft_drop(uint8_t sft) {
  uint16_t n;
  uint8_t __far *t = jft(&n);
  for (uint16_t h = 0; h < n; h++)
    if (t[h] == 0xff) {
      t[h] = sft;
      dos_close(h);
      t[h] = 0xff;
      return;
    }
}

/*
 * Gives the child of a fork its own reference to each open file: for each
 * open handle, a duplicate (INT 21h 45h) adds a reference to the SFT
 * entry, and the kernel clears the new handle without closing it. A file
 * then stays open until the parent and the child have both closed it.
 *
 * Returns 0, or KERNEL_EAGAIN when DOS cannot add a reference; then no
 * reference changes.
 */
static int jft_share(void) {
  uint16_t n;
  uint8_t __far *t = jft(&n);
  for (uint16_t h = 0; h < n; h++) {
    if (t[h] == 0xff)
      continue;
    union REGS r;
    r.h.ah = 0x45;
    r.x.bx = h;
    intdos(&r, &r);
    if (r.x.cflag) {
      /* Undo the references added so far. */
      while (h-- > 0)
        if (t[h] != 0xff)
          sft_drop(t[h]);
      return KERNEL_EAGAIN;
    }
    t[r.x.ax] = 0xff;
  }
  return 0;
}

/*
 * Closes the handles of the program in memory, which is a process that
 * ends.
 */
static void jft_close_all(void) {
  uint16_t n;
  uint8_t __far *t = jft(&n);
  for (uint16_t h = 0; h < n; h++)
    if (t[h] != 0xff)
      dos_close(h);
}

/*
 * Takes away the references of process P, which is not in memory, to the
 * files that its handles point at. The handles are in its image.
 */
static void image_drop_files(const struct proc *p) {
  /* The PSP up to the far pointer to the JFT (offset 34h). */
  uint8_t psp[0x38], t[256];
  if (!image_read(p, image_base(), root_psp, 0, psp, sizeof psp))
    return;
  uint16_t n = *(uint16_t *)(psp + 0x32);
  uint16_t off = *(uint16_t *)(psp + 0x34);
  uint16_t seg = *(uint16_t *)(psp + 0x36);
  if (n > sizeof t || !image_read(p, image_base(), seg, off, t, n))
    return;
  for (uint16_t h = 0; h < n; h++)
    if (t[h] != 0xff)
      sft_drop(t[h]);
}

/*
 * Returns a process ID that no process of the session uses.
 */
static int new_pid(void) {
  for (;;) {
    int pid = next_pid;
    next_pid = next_pid == PID_LAST ? PID_FIRST : next_pid + 1;
    int used = 0;
    for (int i = 0; i < PROC_MAX; i++)
      if (procs[i].state != PROC_FREE && procs[i].pid == pid)
        used = 1;
    if (!used)
      return pid;
  }
}

/*
 * Ends the session: frees the images of the processes other than the
 * running one and takes away their references to files.
 */
static void session_end(void) {
  for (int i = 0; i < PROC_MAX; i++) {
    struct proc *p = &procs[i];
    if (p == cur || p->state == PROC_FREE)
      continue;
    if (p->state != PROC_ZOMBIE)
      image_drop_files(p);
    image_free(p);
    p->state = PROC_FREE;
  }
  cur->state = PROC_FREE;
  image_free(cur);
  cur = 0;
}

/*
 * Starts a session with the caller as its first process, or ends a
 * session whose first process is gone (it ended without KERNEL_EXIT).
 *
 *   pid  the process ID of the caller
 *
 * Returns 0, or KERNEL_EBUSY when the caller is not the program of the
 * session that runs.
 */
static int session_check(int pid) {
  uint16_t psp = current_psp();
  if (cur && psp != root_psp) {
    /* The MCB of a program that ended has another owner. */
    if (*(uint16_t __far *)MK_FP(root_psp - 1, 1) == root_psp)
      return KERNEL_EBUSY;
    session_end();
  }
  if (!cur) {
    root_psp = psp;
    cur = &procs[0];
    *cur = (struct proc){.state = PROC_RUN, .pid = pid, .ppid = 0};
  }
  return 0;
}

/*
 * Returns the next process after the running one that can run, or a null
 * pointer.
 */
static struct proc *next_ready(void) {
  int i = (int)(cur - procs);
  for (int k = 1; k <= PROC_MAX; k++) {
    struct proc *p = &procs[(i + k) % PROC_MAX];
    if (p->state == PROC_READY)
      return p;
  }
  return 0;
}

/*
 * Reaps a child of the running process that ended, as KERNEL_WAIT asks:
 * sets AX = its process ID and DX = its status in the frame of the call.
 *
 *   pid  the child, or -1 for any child
 *
 * Returns 1 when a child was reaped, 0 when matching children run, and -1
 * when no child matches.
 */
static int reap(int pid) {
  int match = 0;
  for (int i = 0; i < PROC_MAX; i++) {
    struct proc *p = &procs[i];
    if (p->state == PROC_FREE || p == cur || p->ppid != cur->pid ||
        (pid != -1 && p->pid != pid))
      continue;
    match = 1;
    if (p->state == PROC_ZOMBIE) {
      ret_ok((uint16_t)p->pid);
      cur_frame()->dx = (uint16_t)p->status;
      p->state = PROC_FREE;
      return 1;
    }
  }
  return match ? 0 : -1;
}

/*
 * Gives the processor to process NEXT: saves the image of the running
 * process when SAVE is set, then loads the image of NEXT and returns to
 * its last kernel call. The caller sets the state of the running process
 * first.
 *
 * Returns 0, or an enum kernel_error when the image cannot be saved; then
 * nothing changes.
 */
static int switch_to(struct proc *next, int save) {
  uint16_t base = image_base();
  if (save) {
    int err = image_save(cur, base);
    if (err)
      return err;
    cur->ss = cur_ss;
    cur->sp = cur_sp;
    dta_save(cur);
  }
  image_load(next, base);
  dta_load(next);
  cur = next;
  cur->state = PROC_RUN;
  slice = KERNEL_SLICE;
  cur_ss = cur->ss;
  cur_sp = cur->sp;
  if (cur->waking) {
    cur->waking = 0;
    reap(cur->wait_pid);
  }
  return 0;
}

/* KERNEL_FORK: see kernel.h. */
void proc_fork(void) {
  struct frame __far *f = cur_frame();
  int err = session_check((int)f->bx);
  if (err) {
    ret_err(err);
    return;
  }
  struct proc *child = 0;
  for (int i = 0; i < PROC_MAX && !child; i++)
    if (procs[i].state == PROC_FREE)
      child = &procs[i];
  if (!child) {
    ret_err(KERNEL_EAGAIN);
    return;
  }
  if ((err = jft_share()) != 0) {
    ret_err(err);
    return;
  }
  int pid = new_pid();
  *child = (struct proc){.state = PROC_READY, .pid = pid, .ppid = cur->pid};
  /* The image of the child returns AX = 0, BX = its process ID. */
  ret_ok(0);
  f->bx = (uint16_t)pid;
  err = image_save(child, image_base());
  f->bx = (uint16_t)cur->pid;
  if (err) {
    uint16_t n;
    uint8_t __far *t = jft(&n);
    for (uint16_t h = 0; h < n; h++)
      if (t[h] != 0xff)
        sft_drop(t[h]);
    image_free(child);
    child->state = PROC_FREE;
    ret_err(err);
    return;
  }
  child->ss = cur_ss;
  child->sp = cur_sp;
  dta_save(child);
  ret_ok((uint16_t)pid);
}

/* KERNEL_EXIT: see kernel.h. */
void proc_exit(void) {
  if (!cur || cur == &procs[0]) {
    if (cur)
      session_end();
    ret_ok(0);
    return;
  }
  struct proc *dead = cur;
  jft_close_all();
  image_free(dead);
  dead->status = (int)cur_frame()->bx;
  dead->state = PROC_ZOMBIE;
  /* Its children go to the first process; its ended children go. */
  for (int i = 0; i < PROC_MAX; i++) {
    struct proc *p = &procs[i];
    if (p->state == PROC_FREE || p->ppid != dead->pid)
      continue;
    if (p->state == PROC_ZOMBIE)
      p->state = PROC_FREE;
    else
      p->ppid = procs[0].pid;
  }
  /* Wake the parent when it waits for this child. */
  for (int i = 0; i < PROC_MAX; i++) {
    struct proc *p = &procs[i];
    if (p->state == PROC_WAIT && p->pid == dead->ppid &&
        (p->wait_pid == -1 || p->wait_pid == dead->pid)) {
      p->state = PROC_READY;
      p->waking = 1;
    }
  }
  struct proc *next = next_ready();
  /* There is always one: the first process waits only for children. */
  if (next)
    switch_to(next, 0);
}

/* KERNEL_WAIT: see kernel.h. */
void proc_wait(void) {
  struct frame __far *f = cur_frame();
  if (!cur) {
    ret_err(KERNEL_ECHILD);
    return;
  }
  int pid = (int)f->bx;
  int r = reap(pid);
  if (r > 0)
    return;
  if (r < 0) {
    ret_err(KERNEL_ECHILD);
    return;
  }
  if (f->cx & KERNEL_WNOHANG) {
    ret_ok(0);
    return;
  }
  struct proc *next = next_ready();
  if (!next) {
    ret_err(KERNEL_ECHILD);
    return;
  }
  cur->state = PROC_WAIT;
  cur->wait_pid = pid;
  int err = switch_to(next, 1);
  if (err) {
    cur->state = PROC_RUN;
    ret_err(err);
  }
}

/*
 * Gives the processor to the next process that can run. The running
 * process stays ready. Does nothing outside a session or when no other
 * process can run.
 */
static void run_next(void) {
  struct proc *next = cur ? next_ready() : 0;
  slice = KERNEL_SLICE;
  if (!next)
    return;
  cur->state = PROC_READY;
  if (switch_to(next, 1))
    cur->state = PROC_RUN;
}

/* KERNEL_YIELD: see kernel.h. */
void proc_yield(void) {
  ret_ok(0);
  run_next();
}

/*
 * Tells whether the code at segment CS can stop for a switch: it must be
 * in the image of the running process (not DOS, the BIOS, a driver or
 * another resident program), and DOS must not be busy.
 */
static int can_preempt(uint16_t cs) {
  if (*in_dos || (crit_err && *crit_err))
    return 0;
  uint16_t base = image_base();
  return cs > base && cs - base < image_paras(base);
}

/*
 * Called on each timer tick, when the kernel does not run. Switches to
 * the next process when the time slice of the running process ended and
 * the interrupted code can stop.
 */
void proc_tick(void) {
  if (!cur || (slice && --slice))
    return;
  if (can_preempt(cur_frame()->cs))
    run_next();
}

/*
 * Finds the DOS busy flags (INT 21h function 34h). Call it once, when the
 * kernel loads.
 *
 * Returns 1.
 */
int proc_init(void) {
  union REGS r;
  struct SREGS s;
  r.h.ah = 0x34;
  segread(&s);
  int86x(0x21, &r, &r, &s);
  in_dos = MK_FP(s.es, r.x.bx);
  /* DOS 3.1 and later keep the critical error flag in the byte before
   * the InDOS flag. */
  r.x.ax = 0x3000;
  intdos(&r, &r);
  if (r.h.al > 3 || (r.h.al == 3 && r.h.ah >= 10))
    crit_err = in_dos - 1;
  return 1;
}

/* Returns 1 when a session runs. */
int proc_active(void) { return cur != 0; }
