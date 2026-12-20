/* signals.c - the POSIX signals on DOS: sigaction, the signal mask,
 * sigqueue, the System V calls, the interval timers, alarm, sigsuspend,
 * sigtimedwait, nanosleep and Ctrl-C (INT 23h). Prints ALL PASSED.
 *
 * Copyright (C) clang-retro contributors.
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception */
#define _XOPEN_SOURCE 500
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

static int failures;
#define CHECK(c)                                          \
  do {                                                    \
    if (!(c)) {                                           \
      printf("FAIL line %d: %s\n", __LINE__, #c);         \
      failures++;                                         \
    }                                                     \
  } while (0)

static volatile int hits, last_sig, last_value, last_code;

/* Counts the signals. */
static void on_sig(int sig) {
  hits++;
  last_sig = sig;
}

/* Keeps the value and the code of a signal from sigqueue. */
static void on_info(int sig, siginfo_t *info, void *uc) {
  (void)uc;
  hits++;
  last_sig = sig;
  last_value = info->si_value.sival_int;
  last_code = info->si_code;
}

/* Tests sigaction, raise, kill, SA_SIGINFO and SA_RESETHAND. */
static void test_actions(void) {
  struct sigaction sa, old;
  memset(&sa, 0, sizeof(sa));
  sa.sa_handler = on_sig;
  sigemptyset(&sa.sa_mask);
  CHECK(sigaction(SIGUSR1, &sa, &old) == 0);
  CHECK(old.sa_handler == SIG_DFL);
  hits = 0;
  CHECK(raise(SIGUSR1) == 0);
  CHECK(hits == 1 && last_sig == SIGUSR1);
  CHECK(kill(getpid(), SIGUSR1) == 0 && hits == 2);
  CHECK(kill(getpid(), 0) == 0 && hits == 2);
  CHECK(kill(12345, SIGUSR1) == -1 && errno == ESRCH);
  CHECK(killpg(getpgrp(), SIGUSR1) == 0 && hits == 3);

  sa.sa_sigaction = on_info;
  sa.sa_flags = SA_SIGINFO;
  CHECK(sigaction(SIGUSR2, &sa, NULL) == 0);
  union sigval v;
  v.sival_int = 42;
  CHECK(sigqueue(getpid(), SIGUSR2, v) == 0);
  CHECK(last_sig == SIGUSR2 && last_value == 42 && last_code == SI_QUEUE);

  sa.sa_handler = on_sig;
  sa.sa_flags = SA_RESETHAND;
  CHECK(sigaction(SIGHUP, &sa, NULL) == 0);
  hits = 0;
  raise(SIGHUP);
  CHECK(hits == 1);
  CHECK(sigaction(SIGHUP, NULL, &old) == 0 && old.sa_handler == SIG_DFL);

  CHECK(sigaction(SIGKILL, &sa, NULL) == -1 && errno == EINVAL);
  CHECK(signal(SIGUSR1, SIG_IGN) == on_sig);
  hits = 0;
  raise(SIGUSR1);
  CHECK(hits == 0);
  signal(SIGUSR1, on_sig);
}

/* Tests the mask: a blocked signal waits, and is delivered when it is
 * unblocked. Also sighold, sigrelse and sigset. */
static void test_mask(void) {
  sigset_t s, p;
  sigemptyset(&s);
  sigaddset(&s, SIGUSR1);
  sigaddset(&s, SIGUSR2);
  sigdelset(&s, SIGUSR2);
  CHECK(sigismember(&s, SIGUSR1) && !sigismember(&s, SIGUSR2));
  CHECK(sigprocmask(SIG_BLOCK, &s, NULL) == 0);
  hits = 0;
  raise(SIGUSR1);
  CHECK(hits == 0);
  CHECK(sigpending(&p) == 0 && sigismember(&p, SIGUSR1));
  CHECK(sigprocmask(SIG_UNBLOCK, &s, NULL) == 0);
  CHECK(hits == 1);
  CHECK(sigpending(&p) == 0 && !sigismember(&p, SIGUSR1));

  CHECK(sighold(SIGUSR1) == 0);
  raise(SIGUSR1);
  CHECK(hits == 1);
  CHECK(sigrelse(SIGUSR1) == 0);
  CHECK(hits == 2);
  CHECK(sigset(SIGUSR1, SIG_HOLD) == on_sig);
  raise(SIGUSR1);
  CHECK(hits == 2);
  CHECK(sigset(SIGUSR1, on_sig) == SIG_HOLD);
  CHECK(hits == 3);
}

/* Tests setitimer, getitimer, alarm, sigsuspend, pause and nanosleep. */
static void test_timers(void) {
  struct itimerval it, cur;
  signal(SIGALRM, on_sig);
  memset(&it, 0, sizeof(it));
  it.it_value.tv_usec = 200000;
  CHECK(setitimer(ITIMER_REAL, &it, NULL) == 0);
  CHECK(getitimer(ITIMER_REAL, &cur) == 0);
  CHECK(cur.it_value.tv_sec == 0 && cur.it_value.tv_usec > 0 && cur.it_value.tv_usec <= 260000);
  hits = 0;
  sigset_t none;
  sigemptyset(&none);
  CHECK(sigsuspend(&none) == -1 && errno == EINTR);
  CHECK(hits == 1 && last_sig == SIGALRM);

  /* A periodic timer: three signals. */
  it.it_value.tv_usec = 60000;
  it.it_interval.tv_usec = 60000;
  hits = 0;
  setitimer(ITIMER_REAL, &it, NULL);
  while (hits < 3)
    pause();
  memset(&it, 0, sizeof(it));
  setitimer(ITIMER_REAL, &it, NULL);
  CHECK(getitimer(ITIMER_REAL, &cur) == 0 && cur.it_value.tv_sec == 0 && cur.it_value.tv_usec == 0);

  /* alarm ends nanosleep early. */
  CHECK(alarm(1) == 0);
  CHECK(alarm(1) == 1);
  struct timespec req = { 5, 0 }, rem = { 0, 0 };
  hits = 0;
  CHECK(nanosleep(&req, &rem) == -1 && errno == EINTR);
  CHECK(hits == 1 && rem.tv_sec >= 3 && rem.tv_sec <= 4);
  CHECK(alarm(0) == 0);
}

/* Tests sigtimedwait with a signal that is pending and with a timeout. */
static void test_wait(void) {
  sigset_t s;
  siginfo_t info;
  sigemptyset(&s);
  sigaddset(&s, SIGUSR2);
  sigprocmask(SIG_BLOCK, &s, NULL);
  union sigval v;
  v.sival_int = 7;
  sigqueue(getpid(), SIGUSR2, v);
  CHECK(sigtimedwait(&s, &info, NULL) == SIGUSR2);
  CHECK(info.si_value.sival_int == 7);
  struct timespec t = { 0, 150000000L };
  CHECK(sigtimedwait(&s, &info, &t) == -1 && errno == EAGAIN);
  int sig = 0;
  raise(SIGUSR2);
  CHECK(sigwait(&s, &sig) == 0 && sig == SIGUSR2);
  sigprocmask(SIG_UNBLOCK, &s, NULL);
}

/* Tests Ctrl-C: INT 23h marks SIGINT, and the next DOS call delivers it. */
static void test_ctrl_c(void) {
  signal(SIGINT, on_sig);
  hits = 0;
  __asm__ volatile("int $0x23" ::: "memory");
  getpid();
  time(NULL);
  CHECK(hits == 1 && last_sig == SIGINT);
  signal(SIGINT, SIG_DFL);
}

int main(void) {
  test_actions();
  test_mask();
  test_timers();
  test_wait();
  test_ctrl_c();
  if (failures == 0)
    printf("ALL PASSED\n");
  return failures != 0;
}
