/* ipc.c - the IPC calls of the C library on DOS: System V message queues,
 * semaphore sets and shared memory, POSIX semaphores and message queues,
 * memory maps, shm_open, asynchronous I/O and (32-bit DOS) ucontext.
 * Prints ALL PASSED.
 *
 * Copyright (C) clang-retro contributors.
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception */
#define _XOPEN_SOURCE 500
#include <aio.h>
#include <errno.h>
#include <fcntl.h>
#include <mqueue.h>
#include <semaphore.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/msg.h>
#include <sys/sem.h>
#include <sys/shm.h>
#include <time.h>
#include <unistd.h>
#ifndef __I86__
#include <ucontext.h>
#endif

static int failures;
#define CHECK(c)                                          \
  do {                                                    \
    if (!(c)) {                                           \
      printf("FAIL line %d: %s\n", __LINE__, #c);         \
      failures++;                                         \
    }                                                     \
  } while (0)

/* A message of the System V queues. */
struct pmsg {
  long type;
  char text[16];
};

/* Tests msgget, msgsnd, msgrcv and msgctl. */
static void test_msg(void) {
  key_t key = ftok(".", 'm');
  CHECK(key != (key_t)-1);
  int q = msgget(key, IPC_CREAT | 0600);
  CHECK(q >= 0);
  CHECK(msgget(key, 0) == q);
  CHECK(msgget(key, IPC_CREAT | IPC_EXCL | 0600) == -1 && errno == EEXIST);
  struct pmsg m = { 2, "two" }, r;
  CHECK(msgsnd(q, &m, 4, 0) == 0);
  m.type = 1;
  strcpy(m.text, "one");
  CHECK(msgsnd(q, &m, 4, 0) == 0);
  struct msqid_ds ds;
  CHECK(msgctl(q, IPC_STAT, &ds) == 0 && ds.msg_qnum == 2);
  CHECK(msgrcv(q, &r, sizeof(r.text), 1, 0) == 4 && strcmp(r.text, "one") == 0);
  CHECK(msgrcv(q, &r, sizeof(r.text), 0, 0) == 4 && r.type == 2);
  CHECK(msgrcv(q, &r, sizeof(r.text), 0, IPC_NOWAIT) == -1 && errno == ENOMSG);
  CHECK(msgctl(q, IPC_RMID, NULL) == 0);
  CHECK(msgsnd(q, &m, 4, 0) == -1);
}

/* The fourth argument of semctl. */
union semun {
  int val;
  struct semid_ds *buf;
  unsigned short *array;
};

/* Tests semget, semop and semctl. */
static void test_sem(void) {
  int s = semget(IPC_PRIVATE, 2, 0600);
  CHECK(s >= 0);
  union semun a;
  a.val = 1;
  CHECK(semctl(s, 0, SETVAL, a) == 0);
  struct sembuf op = { 0, -1, IPC_NOWAIT };
  CHECK(semop(s, &op, 1) == 0);
  CHECK(semctl(s, 0, GETVAL) == 0);
  CHECK(semop(s, &op, 1) == -1 && errno == EAGAIN);
  struct sembuf two[2] = { { 0, 2, 0 }, { 1, 3, 0 } };
  CHECK(semop(s, two, 2) == 0);
  unsigned short vals[2];
  a.array = vals;
  CHECK(semctl(s, 0, GETALL, a) == 0 && vals[0] == 2 && vals[1] == 3);
  CHECK(semctl(s, 0, IPC_RMID) == 0);
}

/* Tests shmget, shmat, shmdt and shmctl. */
static void test_shm(void) {
  int id = shmget(IPC_PRIVATE, 256, 0600);
  CHECK(id >= 0);
  char *p1 = shmat(id, NULL, 0), *p2 = shmat(id, NULL, 0);
  CHECK(p1 != (char *)-1 && p1 == p2);
  strcpy(p1, "shared");
  CHECK(strcmp(p2, "shared") == 0);
  struct shmid_ds ds;
  CHECK(shmctl(id, IPC_STAT, &ds) == 0 && ds.shm_nattch == 2 && ds.shm_segsz == 256);
  CHECK(shmctl(id, IPC_RMID, NULL) == 0);
  CHECK(shmdt(p1) == 0);
  CHECK(shmdt(p2) == 0);
  CHECK(shmdt(p2) == -1);
}

static volatile int alarms;

/* Posts the semaphore from a signal handler. */
static sem_t *alarm_sem;
static void on_alarm(int sig) {
  (void)sig;
  alarms++;
  sem_post(alarm_sem);
}

/* Tests the POSIX semaphores: unnamed and named, with a timeout, and a
 * post from a signal handler. */
static void test_psem(void) {
  sem_t s;
  int v;
  CHECK(sem_init(&s, 0, 1) == 0);
  CHECK(sem_trywait(&s) == 0);
  CHECK(sem_trywait(&s) == -1 && errno == EAGAIN);
  struct timespec t;
  clock_gettime(CLOCK_REALTIME, &t);
  t.tv_nsec += 100000000L;
  if (t.tv_nsec >= 1000000000L) {
    t.tv_nsec -= 1000000000L;
    t.tv_sec++;
  }
  CHECK(sem_timedwait(&s, &t) == -1 && errno == ETIMEDOUT);
  CHECK(sem_post(&s) == 0 && sem_getvalue(&s, &v) == 0 && v == 1);
  CHECK(sem_destroy(&s) == 0);

  sem_t *n = sem_open("/pxsem", O_CREAT | O_EXCL, 0600, 0);
  CHECK(n != SEM_FAILED);
  CHECK(sem_open("/pxsem", 0) == n);
  alarm_sem = n;
  signal(SIGALRM, on_alarm);
  ualarm(100000, 0);
  CHECK(sem_wait(n) == 0 || errno == EINTR);
  CHECK(alarms == 1);
  CHECK(sem_close(n) == 0 && sem_close(n) == 0);
  CHECK(sem_unlink("/pxsem") == 0);
  CHECK(sem_open("/pxsem", 0) == SEM_FAILED && errno == ENOENT);
}

/* Tests the POSIX message queues: the priority order and O_NONBLOCK. */
static void test_mq(void) {
  struct mq_attr a = { 0, 4, 32, 0 };
  mqd_t q = mq_open("/pxq", O_CREAT | O_RDWR | O_NONBLOCK, 0600, &a);
  CHECK(q != (mqd_t)-1);
  CHECK(mq_send(q, "low", 4, 1) == 0);
  CHECK(mq_send(q, "high", 5, 9) == 0);
  CHECK(mq_send(q, "low2", 5, 1) == 0);
  char buf[32];
  unsigned prio;
  CHECK(mq_receive(q, buf, sizeof(buf), &prio) == 5 && prio == 9 && !strcmp(buf, "high"));
  CHECK(mq_receive(q, buf, sizeof(buf), &prio) == 4 && !strcmp(buf, "low"));
  CHECK(mq_receive(q, buf, sizeof(buf), &prio) == 5 && !strcmp(buf, "low2"));
  CHECK(mq_receive(q, buf, sizeof(buf), &prio) == -1 && errno == EAGAIN);
  CHECK(mq_getattr(q, &a) == 0 && a.mq_maxmsg == 4 && a.mq_curmsgs == 0);
  CHECK(mq_close(q) == 0);
  CHECK(mq_unlink("/pxq") == 0);
}

/* Tests mmap of memory and of a file, msync and shm_open. */
static void test_mmap(void) {
  char *m = mmap(NULL, 100, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
  CHECK(m != MAP_FAILED && m[0] == 0 && m[99] == 0);
  CHECK(munmap(m, 100) == 0);

  int fd = open("PXMAP.DAT", O_RDWR | O_CREAT | O_TRUNC | O_BINARY, 0666);
  CHECK(write(fd, "hello world", 11) == 11);
  m = mmap(NULL, 11, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
  CHECK(m != MAP_FAILED && memcmp(m, "hello", 5) == 0);
  memcpy(m, "HELLO", 5);
  CHECK(msync(m, 11, MS_SYNC) == 0);
  char buf[12] = "";
  CHECK(pread(fd, buf, 11, 0) == 11 && memcmp(buf, "HELLO world", 11) == 0);
  m[6] = 'W';
  CHECK(munmap(m, 11) == 0);
  CHECK(pread(fd, buf, 11, 0) == 11 && memcmp(buf, "HELLO World", 11) == 0);
  CHECK(mprotect(buf, 1, PROT_READ) == 0);
  CHECK(mlock(buf, sizeof(buf)) == 0 && munlock(buf, sizeof(buf)) == 0);
  close(fd);
  remove("PXMAP.DAT");

  int s = shm_open("/pxshm", O_RDWR | O_CREAT, 0600);
  CHECK(s >= 0);
  CHECK(ftruncate(s, 64) == 0);
  char *a = mmap(NULL, 64, PROT_READ | PROT_WRITE, MAP_SHARED, s, 0);
  char *b = mmap(NULL, 64, PROT_READ | PROT_WRITE, MAP_SHARED, s, 0);
  CHECK(a != MAP_FAILED && a == b);
  strcpy(a, "both");
  CHECK(strcmp(b, "both") == 0);
  munmap(a, 64);
  munmap(b, 64);
  close(s);
  CHECK(shm_unlink("/pxshm") == 0);
}

/* Tests aio_write, aio_read, aio_error, aio_return and lio_listio. */
static void test_aio(void) {
  int fd = open("PXAIO.DAT", O_RDWR | O_CREAT | O_TRUNC | O_BINARY, 0666);
  static char out[] = "async", in[8];
  struct aiocb w, r;
  memset(&w, 0, sizeof(w));
  w.aio_fildes = fd;
  w.aio_buf = out;
  w.aio_nbytes = 5;
  CHECK(aio_write(&w) == 0);
  const struct aiocb *list[1] = { &w };
  CHECK(aio_suspend(list, 1, NULL) == 0);
  CHECK(aio_error(&w) == 0 && aio_return(&w) == 5);
  memset(&r, 0, sizeof(r));
  r.aio_fildes = fd;
  r.aio_buf = in;
  r.aio_nbytes = 5;
  r.aio_lio_opcode = LIO_READ;
  struct aiocb *ops[1] = { &r };
  CHECK(lio_listio(LIO_WAIT, ops, 1, NULL) == 0);
  CHECK(aio_return(&r) == 5 && memcmp(in, "async", 5) == 0);
  close(fd);
  remove("PXAIO.DAT");
}

#ifndef __I86__
static ucontext_t main_ctx, func_ctx;
static int ctx_steps;

/* Runs in its own context: goes back to main once, then ends. */
static void ctx_func(int a, int b) {
  ctx_steps += a + b;
  swapcontext(&func_ctx, &main_ctx);
  ctx_steps += 100;
}

/* Tests getcontext, makecontext and swapcontext. */
static void test_ucontext(void) {
  static char stack[8192];
  CHECK(getcontext(&func_ctx) == 0);
  func_ctx.uc_stack.ss_sp = stack;
  func_ctx.uc_stack.ss_size = sizeof(stack);
  func_ctx.uc_link = &main_ctx;
  makecontext(&func_ctx, (void (*)(void))ctx_func, 2, 3, 4);
  CHECK(swapcontext(&main_ctx, &func_ctx) == 0);
  CHECK(ctx_steps == 7);
  CHECK(swapcontext(&main_ctx, &func_ctx) == 0);
  CHECK(ctx_steps == 107);
}
#endif

int main(void) {
  test_msg();
  test_sem();
  test_shm();
  test_psem();
  test_mq();
  test_mmap();
  test_aio();
#ifndef __I86__
  test_ucontext();
#endif
  if (failures == 0)
    printf("ALL PASSED\n");
  return failures != 0;
}
