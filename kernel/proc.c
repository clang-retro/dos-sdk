/*
 * The process table and the process calls: fork, exit, wait and yield.
 *
 * A session starts when a program calls fork for the first time; that
 * program is the first process of the session. Its children use the same
 * memory addresses and the same DOS process (PSP): the kernel keeps the
 * image of each process that does not run in XMS (xms.c) and swaps images
 * when it gives the processor to another process. Processes switch when
 * the running one waits, yields or ends, and on the timer (proc_tick).
 * A process can also run another DOS program (INT 21h 4B00h): DOS loads
 * that program into free memory of the image, so it is a part of the
 * process and switches with it. This file also has the signals and the
 * process groups; pipe.c has the pipes.
 */
#include <dos.h>
#include <signal.h>
#include <stdint.h>
#include <string.h>

#include "proc.h"

struct proc procs[PROC_MAX];
struct proc *cur;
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

/* The most programs that a process can start one in the other. */
enum { PSP_DEPTH = 8 };

/* The free DOS memory blocks below the images, which the kernel holds
 * while a session runs (claim_low). */
enum { LOW_MAX = 8 };
static uint16_t low_blocks[LOW_MAX];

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
 * Sets the current PSP of DOS (INT 21h 50h).
 *
 *   psp  the segment of the PSP
 */
static void set_psp(uint16_t psp) {
  union REGS r;
  r.h.ah = 0x50;
  r.x.bx = psp;
  intdos(&r, &r);
}

/*
 * Returns the parent of the program with the PSP at segment PSP (PSP
 * offset 16h).
 */
static uint16_t psp_parent(uint16_t psp) {
  return *(uint16_t __far *)MK_FP(psp, 0x16);
}

/*
 * Tells whether the program with the PSP at segment PSP is the first
 * program of the session, or a program that it started.
 */
static int in_session(uint16_t psp) {
  for (int k = 0; k < PSP_DEPTH; k++) {
    if (psp == root_psp)
      return 1;
    uint16_t parent = psp_parent(psp);
    if (parent == psp || parent == 0)
      return 0;
    psp = parent;
  }
  return 0;
}

/* The vectors that DOS sets for each program: INT 22h (terminate address),
 * 23h (Ctrl-C) and 24h (critical error). */
static uint32_t __far *dos_vectors(void) {
  return (uint32_t __far *)MK_FP(0, 0x22 * 4);
}

/*
 * Saves the DOS state of the running program in process P: the current
 * PSP, the disk transfer address and the vectors of INT 22h to 24h.
 */
static void state_save(struct proc *p) {
  union REGS r;
  struct SREGS s;
  p->psp = current_psp();
  r.h.ah = 0x2f;
  segread(&s);
  intdosx(&r, &r, &s);
  p->dta_seg = s.es;
  p->dta_off = r.x.bx;
  _fmemcpy(p->vec, dos_vectors(), sizeof p->vec);
}

/*
 * Sets the DOS state of process P (see state_save).
 */
static void state_load(const struct proc *p) {
  union REGS r;
  struct SREGS s;
  set_psp(p->psp);
  segread(&s);
  r.h.ah = 0x1a;
  r.x.dx = p->dta_off;
  s.ds = p->dta_seg;
  intdosx(&r, &r, &s);
  _disable();
  _fmemcpy(dos_vectors(), p->vec, sizeof p->vec);
  _enable();
}

/*
 * Holds the free DOS memory blocks below the images while a session runs:
 * the kernel becomes their owner. DOS then puts all the memory of a
 * program that a process starts in the image of that process, where no
 * other process can see or free it.
 */
static void claim_low(void) {
  union REGS r;
  struct SREGS s;
  r.h.ah = 0x52;
  segread(&s);
  intdosx(&r, &r, &s);
  uint16_t seg = *(uint16_t __far *)MK_FP(s.es, r.x.bx - 2);
  int n = 0;
  while (seg < image_base() && n < LOW_MAX) {
    uint16_t __far *owner = MK_FP(seg, 1);
    if (*owner == 0) {
      *owner = _psp;
      low_blocks[n++] = seg;
    }
    if (*(char __far *)MK_FP(seg, 0) != 'M')
      break;
    seg += 1 + *(uint16_t __far *)MK_FP(seg, 3);
  }
}

/* Gives back the blocks that claim_low holds. */
static void release_low(void) {
  for (int i = 0; i < LOW_MAX && low_blocks[i]; i++) {
    uint16_t __far *owner = MK_FP(low_blocks[i], 1);
    if (*owner == _psp)
      *owner = 0;
    low_blocks[i] = 0;
  }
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
uint8_t __far *proc_jft(uint16_t *count) {
  *count = *(uint16_t __far *)MK_FP(root_psp, 0x32);
  return *(uint8_t __far *__far *)MK_FP(root_psp, 0x34);
}

/*
 * Finds the job file table of the program that runs now: the first
 * program of the session, or a program that it started. See proc_jft.
 */
uint8_t __far *proc_cur_jft(uint16_t *count) {
  uint16_t psp = current_psp();
  *count = *(uint16_t __far *)MK_FP(psp, 0x32);
  return *(uint8_t __far *__far *)MK_FP(psp, 0x34);
}

/*
 * Counts the handles of the running process to SFT entry SFT: in the job
 * file table of the program that runs now and of each program that
 * started it, up to the first program of the session.
 */
unsigned proc_sft_refs(uint8_t sft) {
  unsigned c = 0;
  uint16_t psp = current_psp();
  for (int k = 0; k < PSP_DEPTH; k++) {
    uint16_t n = *(uint16_t __far *)MK_FP(psp, 0x32);
    uint8_t __far *t = *(uint8_t __far *__far *)MK_FP(psp, 0x34);
    for (uint16_t h = 0; h < n; h++)
      c += t[h] == sft;
    if (psp == root_psp)
      break;
    psp = psp_parent(psp);
  }
  return c;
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
  uint8_t __far *t = proc_jft(&n);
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
  uint8_t __far *t = proc_jft(&n);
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
  uint8_t __far *t = proc_jft(&n);
  for (uint16_t h = 0; h < n; h++)
    if (t[h] != 0xff)
      dos_close(h);
}

/*
 * Takes away the references of process P, which is not in memory, to the
 * files that its handles point at. The handles are in its image.
 */
static void image_drop_files(const struct proc *p) {
  /* Each PSP up to the far pointer to the JFT (offset 34h): that of the
   * program that ran last, then those of the programs that started it. */
  uint8_t psp[0x38], t[256];
  uint16_t seg = p->psp ? p->psp : root_psp;
  for (int k = 0; k < PSP_DEPTH; k++) {
    if (!image_read(p, image_base(), seg, 0, psp, sizeof psp))
      return;
    uint16_t n = *(uint16_t *)(psp + 0x32);
    uint16_t off = *(uint16_t *)(psp + 0x34);
    uint16_t jseg = *(uint16_t *)(psp + 0x36);
    if (n > sizeof t || !image_read(p, image_base(), jseg, off, t, n))
      return;
    for (uint16_t h = 0; h < n; h++)
      if (t[h] != 0xff)
        sft_drop(t[h]);
    if (seg == root_psp)
      return;
    seg = *(uint16_t *)(psp + 0x16);
  }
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
  pipe_reset();
  release_low();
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
    *cur = (struct proc){.state = PROC_RUN, .pid = pid, .ppid = 0,
                         .pgid = pid};
    claim_low();
  }
  return 0;
}

/*
 * Returns the next process after the running one that can run, or a null
 * pointer. A process that waits for a pipe can run again when the pipe
 * has what it waits for.
 */
static struct proc *next_ready(void) {
  /* A program that a process started may have ended, and DOS closed its
   * handles: close the pipe ends that lost their last handle. */
  pipe_collect();
  int i = (int)(cur - procs);
  for (int k = 1; k < PROC_MAX; k++) {
    struct proc *p = &procs[(i + k) % PROC_MAX];
    if (p->state == PROC_BLOCK && pipe_ready(p))
      p->state = PROC_READY;
    if (p->state == PROC_READY)
      return p;
  }
  return 0;
}

/*
 * Ends the wait of the running process, which a signal interrupted: a
 * wait for a child fails with KERNEL_EINTR. A read or a write of a pipe
 * does not run again; it returns the bytes that it wrote, or the DOS
 * error KERNEL_DOS_EINTR.
 */
static void interrupted(void) {
  struct frame __far *f = cur_frame();
  if (cur->intr == PROC_WAIT) {
    ret_err(KERNEL_EINTR);
  } else {
    f->ip += 2; /* the INT 21h that pipe.c made run again */
    if (cur->done) {
      f->dx -= cur->done;
      f->cx += cur->done;
      ret_ok(cur->done);
    } else {
      ret_err(KERNEL_DOS_EINTR);
    }
  }
  cur->done = 0;
  cur->intr = 0;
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
 * Gives the processor to process NEXT: saves the image and the context of
 * the running process when SAVE is set, then loads the image and the
 * context of NEXT and returns to its last kernel call. The caller sets
 * the state of the running process first.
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
    state_save(cur);
    pipe_count(cur);
  }
  ctx_busy();
  image_load(next, base);
  state_load(next);
  ctx_load(next);
  cur = next;
  cur->state = PROC_RUN;
  slice = KERNEL_SLICE;
  cur_ss = cur->ss;
  cur_sp = cur->sp;
  if (cur->waking) {
    cur->waking = 0;
    cur->intr = 0;
    reap(cur->wait_pid);
  } else if (cur->intr) {
    interrupted();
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
  *child = (struct proc){.state = PROC_READY,
                         .pid = pid,
                         .ppid = cur->pid,
                         .pgid = cur->pgid,
                         .sig_seg = cur->sig_seg,
                         .sig_off = cur->sig_off,
                         .chk_seg = cur->chk_seg,
                         .chk_off = cur->chk_off};
  state_save(child);
  /* The child has the same handles as the parent. */
  pipe_count(child);
  /* The image of the child returns AX = 0, BX = its process ID. */
  ret_ok(0);
  f->bx = (uint16_t)pid;
  err = image_save(child, image_base());
  f->bx = (uint16_t)cur->pid;
  if (err) {
    uint16_t n;
    uint8_t __far *t = proc_jft(&n);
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
  ret_ok((uint16_t)pid);
}

/*
 * Returns the process with process ID PID, or a null pointer.
 */
static struct proc *find(int pid) {
  for (int i = 0; i < PROC_MAX; i++)
    if (procs[i].state != PROC_FREE && procs[i].pid == pid)
      return &procs[i];
  return 0;
}

/*
 * Tells whether signal SIG does nothing by default. Such a signal does
 * not stop a wait.
 */
static int quiet(int sig) {
  return sig == SIGCHLD || sig == SIGURG || sig == SIGWINCH ||
         sig == SIGCONT;
}

static void ended(struct proc *dead, int status);

/*
 * Sends signal SIG to process P: sets the byte of SIG and the flag in the
 * image of P (KERNEL_SIGINIT), and ends a wait of P. SIGKILL, and any
 * signal that is not quiet when P has no signal table or runs another
 * program in place of itself (KERNEL_EXEC), end a child process at once.
 * The C library of P then runs the action of the signal.
 */
static void deliver(struct proc *p, int sig) {
  int child = p != &procs[0] && p != cur;
  int dfl = !p->sig_seg || p->exec;
  if (child && (sig == SIGKILL || (dfl && !quiet(sig)))) {
    image_drop_files(p);
    ended(p, sig);
    return;
  }
  if (!p->sig_seg)
    return;
  uint8_t one = 1;
  if (p == cur) {
    *(uint8_t __far *)MK_FP(p->sig_seg, p->sig_off + sig) = 1;
    *(uint8_t __far *)MK_FP(p->chk_seg, p->chk_off) = 1;
  } else {
    image_write(p, image_base(), p->sig_seg, p->sig_off + sig, &one, 1);
    image_write(p, image_base(), p->chk_seg, p->chk_off, &one, 1);
  }
  if (!quiet(sig) && (p->state == PROC_WAIT || p->state == PROC_BLOCK)) {
    p->intr = p->state;
    p->state = PROC_READY;
  }
}

/*
 * Records that process DEAD ended with wait status STATUS, after its
 * files are closed: frees its image, gives its children to the first
 * process, wakes its parent when the parent waits for it, sends SIGCHLD
 * to the parent and closes the pipe ends that no process has now.
 */
static void ended(struct proc *dead, int status) {
  image_free(dead);
  memset(dead->refs, 0, sizeof dead->refs);
  dead->status = status;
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
  struct proc *parent = find(dead->ppid);
  if (parent) {
    /* Wake the parent when it waits for this child. */
    if (parent->state == PROC_WAIT &&
        (parent->wait_pid == -1 || parent->wait_pid == dead->pid)) {
      parent->state = PROC_READY;
      parent->waking = 1;
    }
    deliver(parent, SIGCHLD);
  }
  pipe_collect();
}

/*
 * Ends the running process, a child, with wait status STATUS, and runs
 * the next process.
 */
static void exit_child(int status) {
  jft_close_all();
  ended(cur, status);
  struct proc *next = next_ready();
  /* There is one, unless all the other processes wait for each other. */
  if (next)
    switch_to(next, 0);
}

/* KERNEL_EXIT: see kernel.h. */
void proc_exit(void) {
  if (!cur || cur == &procs[0]) {
    if (cur)
      session_end();
    ret_ok(0);
    return;
  }
  exit_child((int)cur_frame()->bx);
}

/*
 * Answers INT 21h function 4Ch (end the program) in a session. A child
 * ends with exit status AL. The first process ends the session; then DOS
 * ends the program.
 *
 * Returns 1 when the kernel answered the call, 0 to pass it to DOS.
 */
int proc_dos_exit(void) {
  /* A program that a process started ends through DOS, which returns to
   * the process. */
  if (current_psp() != root_psp)
    return 0;
  if (cur == &procs[0]) {
    session_end();
    return 0;
  }
  exit_child((cur_frame()->ax & 0xff) << 8);
  return 1;
}

/*
 * Tells whether the running program is the process of a session: the
 * kernel serves its INT 21h calls only then.
 */
int proc_in_session(void) { return cur && in_session(current_psp()); }

/*
 * Gives the processor to the next process that can run, while the running
 * process waits for a pipe (cur->pipe, cur->end).
 *
 * Returns 0, or -1 when no other process can run; then the running
 * process stays running.
 */
int proc_block(void) {
  cur->state = PROC_BLOCK;
  struct proc *next = next_ready();
  if (!next || switch_to(next, 1)) {
    cur->state = PROC_RUN;
    return -1;
  }
  return 0;
}

/*
 * Starts a session for a program that calls pipe or KERNEL_SIGINIT
 * before its first fork. The first process has the PSP segment as its
 * process ID.
 *
 * Returns 0 or an enum kernel_error.
 */
int proc_session(void) { return session_check((int)current_psp()); }

/* KERNEL_SIGINIT: see kernel.h. */
void proc_sigint(void) {
  struct frame __far *f = cur_frame();
  int err = proc_session();
  if (err) {
    ret_err(err);
    return;
  }
  cur->sig_seg = f->es;
  cur->sig_off = f->bx;
  cur->chk_seg = f->cx;
  cur->chk_off = f->dx;
  ret_ok(0);
}

/* KERNEL_EXEC: see kernel.h. */
void proc_exec(void) {
  if (cur)
    cur->exec = cur_frame()->bx != 0;
  ret_ok(0);
}

/* KERNEL_KILL: see kernel.h. */
void proc_kill(void) {
  struct frame __far *f = cur_frame();
  int pid = (int)f->bx, sig = (int)f->cx;
  if (!cur) {
    ret_err(KERNEL_ESRCH);
    return;
  }
  if (sig < 0 || sig >= NSIG) {
    ret_err(KERNEL_EINVAL);
    return;
  }
  int found = 0, self = 0;
  for (int i = 0; i < PROC_MAX; i++) {
    struct proc *p = &procs[i];
    if (p->state == PROC_FREE)
      continue;
    int match = pid > 0    ? p->pid == pid
                : pid == 0 ? p->pgid == cur->pgid
                : pid == -1 ? p != cur
                            : p->pgid == -pid;
    if (!match)
      continue;
    found = 1;
    if (p == cur)
      self = 1;
    else if (sig && p->state != PROC_ZOMBIE)
      deliver(p, sig);
  }
  if (!found) {
    ret_err(KERNEL_ESRCH);
    return;
  }
  ret_ok(0);
  f->dx = (uint16_t)self;
}

/*
 * Returns the process that a process group call names: the caller for
 * PID 0. Sets the error KERNEL_ESRCH and returns a null pointer when there
 * is none.
 */
static struct proc *group_target(int pid) {
  struct proc *p = !cur ? 0 : pid == 0 ? cur : find(pid);
  if (!p || p->state == PROC_ZOMBIE) {
    ret_err(KERNEL_ESRCH);
    return 0;
  }
  return p;
}

/* KERNEL_SETPGID: see kernel.h. */
void proc_setpgid(void) {
  struct frame __far *f = cur_frame();
  if (!cur && proc_session()) {
    ret_err(KERNEL_ESRCH);
    return;
  }
  struct proc *p = group_target((int)f->bx);
  if (!p)
    return;
  int pgid = f->cx ? (int)f->cx : p->pid;
  if (p != cur && p->ppid != cur->pid) {
    ret_err(KERNEL_ESRCH);
    return;
  }
  /* The group must be the process itself, or a group of the session. */
  int known = pgid == p->pid;
  for (int i = 0; i < PROC_MAX && !known; i++)
    known = procs[i].state != PROC_FREE && procs[i].pgid == pgid;
  if (!known) {
    ret_err(KERNEL_EPERM);
    return;
  }
  p->pgid = pgid;
  ret_ok(0);
}

/* KERNEL_GETPGID: see kernel.h. */
void proc_getpgid(void) {
  struct proc *p = group_target((int)cur_frame()->bx);
  if (p)
    ret_ok((uint16_t)p->pgid);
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
 * Tells whether the code at segment CS is in the image of the running
 * process (not DOS, the BIOS, a driver or another resident program).
 */
static int in_image(uint16_t cs) {
  uint16_t base = image_base();
  return cs > base && cs - base < image_paras(base);
}

/*
 * Tells whether the code at segment CS can stop for a switch: it must be
 * in the image of the running process, and DOS must not be busy.
 */
static int can_preempt(uint16_t cs) {
  if (*in_dos || (crit_err && *crit_err))
    return 0;
  return in_image(cs);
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
 * Called on INT 28h, when the kernel does not run. DOS calls INT 28h
 * while it waits for a key (INT 21h functions 01h to 0Ch), and a program
 * can call it when it has nothing to do. Gives the processor to the next
 * process that can run, when the running process waits in DOS (InDOS is
 * 1, and the kernel swaps the SDA) or calls INT 28h from its image.
 */
void proc_idle(void) {
  if (!cur || (crit_err && *crit_err) || *in_dos > 1)
    return;
  if (*in_dos ? !ctx_sda() || !proc_in_session()
              : !in_image(cur_frame()->cs))
    return;
  run_next();
}

/*
 * Finds the DOS busy flags (INT 21h function 34h), the 8087 and the DOS
 * swappable data area (ctx_init). Call it once, when the kernel loads.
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
  ctx_init((uint16_t)r.h.al << 8 | r.h.ah);
  return 1;
}

/* Returns 1 when a session runs. */
int proc_active(void) { return cur != 0; }
