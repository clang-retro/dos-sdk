/* threads.c - POSIX threads on DOS: create, join, detach, mutexes,
 * condition variables, keys, once, read-write locks, cancellation,
 * scheduling and the calls that wait while other threads run. Prints
 * ALL PASSED.
 *
 * Copyright (C) clang-retro contributors.
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception */
#define _XOPEN_SOURCE 500
#include <errno.h>
#include <pthread.h>
#include <sched.h>
#include <semaphore.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static int failures;
#define CHECK(c)                                          \
  do {                                                    \
    if (!(c)) {                                           \
      printf("FAIL line %d: %s\n", __LINE__, #c);         \
      failures++;                                         \
    }                                                     \
  } while (0)

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t ready = PTHREAD_COND_INITIALIZER;
static int counter, stage;

/* Adds to the counter with the mutex, and gives the processor away. */
static void *adder(void *arg) {
  int i, n = *(int *)arg;
  char local[32];
  for (i = 0; i < n; i++) {
    pthread_mutex_lock(&lock);
    counter++;
    pthread_mutex_unlock(&lock);
    sched_yield();
  }
  sprintf(local, "done %d", n);
  return (void *)(intptr_t)(strcmp(local, "done 50") == 0 ? 1 : 2);
}

/* Waits for stage 1, then sets stage 2. */
static void *waiter(void *arg) {
  (void)arg;
  pthread_mutex_lock(&lock);
  while (stage != 1)
    pthread_cond_wait(&ready, &lock);
  stage = 2;
  pthread_cond_signal(&ready);
  pthread_mutex_unlock(&lock);
  return NULL;
}

static pthread_key_t key;
static int key_dtor_runs;

/* Counts the destructor calls of the key. */
static void key_dtor(void *v) {
  (void)v;
  key_dtor_runs++;
}

/* Sets its own value of the key. */
static void *keyer(void *arg) {
  pthread_setspecific(key, arg);
  sched_yield();
  return pthread_getspecific(key);
}

static pthread_once_t once = PTHREAD_ONCE_INIT;
static int once_runs;
static void once_fn(void) { once_runs++; }

static sem_t sem;

/* Sleeps, then posts the semaphore. */
static void *poster(void *arg) {
  (void)arg;
  usleep(50000);
  sem_post(&sem);
  return NULL;
}

/* Tests create, join, mutexes and the order of the threads. */
static void test_basic(void) {
  pthread_t a, b;
  int n = 50;
  void *r1, *r2;
  CHECK(pthread_create(&a, NULL, adder, &n) == 0);
  CHECK(pthread_create(&b, NULL, adder, &n) == 0);
  CHECK(pthread_join(a, &r1) == 0 && pthread_join(b, &r2) == 0);
  CHECK(r1 == (void *)1 && r2 == (void *)1);
  CHECK(counter == 100);
  CHECK(pthread_equal(pthread_self(), pthread_self()));
}

/* Tests condition variables. */
static void test_cond(void) {
  pthread_t w;
  CHECK(pthread_create(&w, NULL, waiter, NULL) == 0);
  sched_yield();
  pthread_mutex_lock(&lock);
  stage = 1;
  pthread_cond_signal(&ready);
  while (stage != 2)
    pthread_cond_wait(&ready, &lock);
  pthread_mutex_unlock(&lock);
  CHECK(pthread_join(w, NULL) == 0);
}

/* Tests keys and once. */
static void test_keys(void) {
  pthread_t t;
  void *r;
  CHECK(pthread_key_create(&key, key_dtor) == 0);
  pthread_setspecific(key, (void *)1);
  CHECK(pthread_create(&t, NULL, keyer, (void *)2) == 0);
  CHECK(pthread_join(t, &r) == 0 && r == (void *)2);
  CHECK(pthread_getspecific(key) == (void *)1);
  CHECK(key_dtor_runs == 1);
  pthread_once(&once, once_fn);
  pthread_once(&once, once_fn);
  CHECK(once_runs == 1);
}

/* Tests that sem_wait and the sleeps let other threads run. */
static void test_wait(void) {
  pthread_t t;
  CHECK(sem_init(&sem, 0, 0) == 0);
  CHECK(pthread_create(&t, NULL, poster, NULL) == 0);
  CHECK(sem_wait(&sem) == 0);
  CHECK(pthread_join(t, NULL) == 0);
}

static pthread_rwlock_t rw = PTHREAD_RWLOCK_INITIALIZER;
static int rw_value;

/* Gets the write lock and changes the value while the main thread waits
   for a read lock. */
static void *rw_writer(void *arg) {
  (void)arg;
  pthread_rwlock_wrlock(&rw);
  sched_yield();
  rw_value = 1;
  pthread_rwlock_unlock(&rw);
  return NULL;
}

/* Tests read-write locks. */
static void test_rwlock(void) {
  pthread_t t;
  CHECK(pthread_rwlock_rdlock(&rw) == 0);
  CHECK(pthread_rwlock_rdlock(&rw) == 0);
  CHECK(pthread_rwlock_trywrlock(&rw) == EBUSY);
  CHECK(pthread_rwlock_unlock(&rw) == 0 && pthread_rwlock_unlock(&rw) == 0);
  CHECK(pthread_rwlock_unlock(&rw) == EPERM);
  CHECK(pthread_rwlock_wrlock(&rw) == 0);
  CHECK(pthread_rwlock_tryrdlock(&rw) == EDEADLK);
  CHECK(pthread_rwlock_unlock(&rw) == 0);
  CHECK(pthread_create(&t, NULL, rw_writer, NULL) == 0);
  sched_yield();
  CHECK(pthread_rwlock_rdlock(&rw) == 0);
  CHECK(rw_value == 1);
  CHECK(pthread_rwlock_unlock(&rw) == 0);
  CHECK(pthread_join(t, NULL) == 0);
  CHECK(pthread_rwlock_destroy(&rw) == 0);
}

static int cleanups;

/* A cleanup handler: adds its argument to cleanups. */
static void cleanup(void *arg) { cleanups += (int)(intptr_t)arg; }

/* Waits for a signal that never comes, so that the main thread can
   cancel it in pthread_cond_wait. */
static void *cond_victim(void *arg) {
  (void)arg;
  pthread_mutex_lock(&lock);
  pthread_cleanup_push(cleanup, (void *)1);
  pthread_cleanup_push((void (*)(void *))pthread_mutex_unlock, &lock);
  for (;;)
    pthread_cond_wait(&ready, &lock);
  pthread_cleanup_pop(1);
  pthread_cleanup_pop(1);
  return NULL;
}

/* Disables cancellation, then sleeps; the cancel acts at testcancel. */
static void *sleep_victim(void *arg) {
  int old;
  (void)arg;
  pthread_cleanup_push(cleanup, (void *)10);
  pthread_setcancelstate(PTHREAD_CANCEL_DISABLE, &old);
  usleep(20000);
  pthread_setcancelstate(old, NULL);
  cleanups += 100;
  pthread_testcancel();
  cleanups += 1000;
  pthread_cleanup_pop(0);
  return NULL;
}

/* Asynchronous cancellation: ends at the next thread switch. */
static void *async_victim(void *arg) {
  (void)arg;
  pthread_setcanceltype(PTHREAD_CANCEL_ASYNCHRONOUS, NULL);
  for (;;)
    sched_yield();
  return NULL;
}

/* Tests cancellation and the cleanup handlers. */
static void test_cancel(void) {
  pthread_t t;
  void *r;
  CHECK(pthread_create(&t, NULL, cond_victim, NULL) == 0);
  sched_yield();
  CHECK(pthread_cancel(t) == 0);
  CHECK(pthread_join(t, &r) == 0 && r == PTHREAD_CANCELED);
  CHECK(cleanups == 1);
  CHECK(pthread_mutex_trylock(&lock) == 0 && pthread_mutex_unlock(&lock) == 0);

  cleanups = 0;
  CHECK(pthread_create(&t, NULL, sleep_victim, NULL) == 0);
  sched_yield();
  CHECK(pthread_cancel(t) == 0);
  CHECK(pthread_join(t, &r) == 0 && r == PTHREAD_CANCELED);
  CHECK(cleanups == 110);

  CHECK(pthread_create(&t, NULL, async_victim, NULL) == 0);
  sched_yield();
  CHECK(pthread_cancel(t) == 0);
  CHECK(pthread_join(t, &r) == 0 && r == PTHREAD_CANCELED);

  /* A cleanup handler that is popped without execute does not run. */
  cleanups = 0;
  pthread_cleanup_push(cleanup, (void *)5);
  pthread_cleanup_pop(0);
  CHECK(cleanups == 0);
}

static char own_stack[4096];

/* Gives the address of a local variable, to show which stack the
   thread runs on. */
static void *where(void *arg) {
  char local;
  char *volatile p = &local;
  (void)arg;
  return p;
}

/* Tests the thread attributes, a stack of the program and the
   scheduling calls. */
static void test_attr(void) {
  pthread_attr_t a;
  pthread_t t;
  struct sched_param p;
  struct timespec ts;
  void *r, *addr;
  size_t size;
  int v, policy;
  CHECK(pthread_attr_init(&a) == 0);
  CHECK(pthread_attr_setscope(&a, PTHREAD_SCOPE_SYSTEM) == 0);
  CHECK(pthread_attr_getscope(&a, &v) == 0 && v == PTHREAD_SCOPE_SYSTEM);
  CHECK(pthread_attr_setinheritsched(&a, PTHREAD_EXPLICIT_SCHED) == 0);
  CHECK(pthread_attr_getinheritsched(&a, &v) == 0 && v == PTHREAD_EXPLICIT_SCHED);
  CHECK(pthread_attr_setschedpolicy(&a, SCHED_RR) == 0);
  CHECK(pthread_attr_getschedpolicy(&a, &v) == 0 && v == SCHED_RR);
  p.sched_priority = sched_get_priority_max(SCHED_RR);
  CHECK(p.sched_priority > sched_get_priority_min(SCHED_RR));
  CHECK(pthread_attr_setschedparam(&a, &p) == 0);
  CHECK(pthread_attr_setguardsize(&a, 512) == 0);
  CHECK(pthread_attr_getguardsize(&a, &size) == 0 && size == 512);
  CHECK(pthread_attr_setstack(&a, own_stack, sizeof own_stack) == 0);
  CHECK(pthread_attr_getstack(&a, &addr, &size) == 0 && addr == own_stack
        && size == sizeof own_stack);
  CHECK(pthread_attr_getstackaddr(&a, &addr) == 0 && addr == own_stack + sizeof own_stack);
  CHECK(pthread_create(&t, &a, where, NULL) == 0);
  CHECK(pthread_getschedparam(t, &policy, &p) == 0 && policy == SCHED_RR
        && p.sched_priority == sched_get_priority_max(SCHED_RR));
  p.sched_priority = 1;
  CHECK(pthread_setschedparam(t, SCHED_FIFO, &p) == 0);
  p.sched_priority = 99;
  CHECK(pthread_setschedparam(t, SCHED_FIFO, &p) == EINVAL);
  CHECK(pthread_join(t, &r) == 0);
  CHECK((char *)r >= own_stack && (char *)r < own_stack + sizeof own_stack);
  CHECK(pthread_attr_destroy(&a) == 0);

  CHECK(pthread_setconcurrency(3) == 0 && pthread_getconcurrency() == 3);
  CHECK(sched_getscheduler(0) == SCHED_OTHER);
  CHECK(sched_getparam(0, &p) == 0 && p.sched_priority == 0);
  CHECK(sched_rr_get_interval(0, &ts) == 0 && ts.tv_sec == 0 && ts.tv_nsec > 0);
  CHECK(sched_getscheduler(12345) == -1 && errno == ESRCH);
}

/* Tests the attributes of mutexes, condition variables and read-write
   locks. */
static void test_sync_attr(void) {
  pthread_mutexattr_t ma;
  pthread_condattr_t ca;
  pthread_rwlockattr_t ra;
  pthread_mutex_t m;
  int v;
  CHECK(pthread_mutexattr_init(&ma) == 0);
  CHECK(pthread_mutexattr_setprotocol(&ma, PTHREAD_PRIO_PROTECT) == 0);
  CHECK(pthread_mutexattr_getprotocol(&ma, &v) == 0 && v == PTHREAD_PRIO_PROTECT);
  CHECK(pthread_mutexattr_setprioceiling(&ma, 5) == 0);
  CHECK(pthread_mutexattr_getprioceiling(&ma, &v) == 0 && v == 5);
  CHECK(pthread_mutexattr_setpshared(&ma, PTHREAD_PROCESS_SHARED) == 0);
  CHECK(pthread_mutexattr_getpshared(&ma, &v) == 0 && v == PTHREAD_PROCESS_SHARED);
  CHECK(pthread_mutex_init(&m, &ma) == 0);
  CHECK(pthread_mutex_getprioceiling(&m, &v) == 0 && v == 5);
  CHECK(pthread_mutex_setprioceiling(&m, 7, &v) == 0 && v == 5);
  CHECK(pthread_mutex_getprioceiling(&m, &v) == 0 && v == 7);
  CHECK(pthread_mutex_destroy(&m) == 0);
  CHECK(pthread_condattr_init(&ca) == 0);
  CHECK(pthread_condattr_setpshared(&ca, PTHREAD_PROCESS_SHARED) == 0);
  CHECK(pthread_condattr_getpshared(&ca, &v) == 0 && v == PTHREAD_PROCESS_SHARED);
  CHECK(pthread_rwlockattr_init(&ra) == 0);
  CHECK(pthread_rwlockattr_setpshared(&ra, 7) == EINVAL);
  CHECK(pthread_rwlockattr_getpshared(&ra, &v) == 0 && v == PTHREAD_PROCESS_PRIVATE);
  CHECK(pthread_atfork(NULL, NULL, NULL) == 0);
}

int main(void) {
  test_basic();
  test_cond();
  test_keys();
  test_wait();
  test_rwlock();
  test_cancel();
  test_attr();
  test_sync_attr();
  if (failures == 0)
    printf("ALL PASSED\n");
  return failures != 0;
}
