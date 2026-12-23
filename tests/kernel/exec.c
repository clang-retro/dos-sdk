/*
 * Tests exec and spawn in the process kernel: a child runs a plain DOS
 * program (EXECHILD.EXE, exechild.c) in place of itself, the parent
 * continues while it runs, and waitpid gets its exit code. Also a program
 * that reads a pipe, posix_spawn with file actions, spawn with P_NOWAIT,
 * a signal to a child that runs a program, and a program that is not
 * there. As a 32-bit program, the program that a child runs runs alone.
 *
 * Prints "ALL PASSED" when all checks pass.
 */
#include <dos.h>
#include <errno.h>
#include <process.h>
#include <sched.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

/* The BIOS tick count (0040:006Ch), low word: in 32-bit DOS at its linear
 * address. */
#ifdef __DPMI__
#define BIOS_TICKS ((volatile unsigned short *)0x46c)
#else
#define BIOS_TICKS ((volatile unsigned short __far *)MK_FP(0x40, 0x6c))
#endif

/* The plain DOS program: in the current directory. */
#define CHILD "EXECHILD.EXE"

extern char **environ;

static int failed;

/*
 * Prints the result of one check.
 *
 *   name  the name of the check
 *   ok    nonzero when the check passed
 */
static void check(const char *name, int ok) {
  printf("%s %s\n", name, ok ? "ok" : "FAILED");
  if (!ok)
    failed = 1;
}

/* Returns the BIOS tick count (0040:006Ch), low word. */
static unsigned short ticks(void) { return *BIOS_TICKS; }

/*
 * Starts a child process that runs CHILD with the arguments A1 and A2 in
 * place of itself.
 *
 * Returns the process ID of the child.
 */
static pid_t run_child(const char *a1, const char *a2) {
  fflush(stdout);
  pid_t c = fork();
  if (c == 0) {
    execl(CHILD, "EXECHILD", a1, a2, (char *)NULL);
    _exit(127);
  }
  return c;
}

/*
 * Waits for child C.
 *
 * Returns its exit code, or -1 when it did not exit normally.
 */
static int exit_code(pid_t c) {
  int st = 0;
  if (waitpid(c, &st, 0) != c || !WIFEXITED(st))
    return -1;
  return WEXITSTATUS(st);
}

int main(void) {
  setvbuf(stdout, NULL, _IONBF, 0);
  /* exec: waitpid gets the exit code of the program. */
  pid_t c = run_child("exit", "42");
  check("exec-status", c > 0 && exit_code(c) == 42);

  /* The parent continues while the program runs (for 12 ticks): it sees
   * the time go on before the child ends. In 32-bit DOS the program runs
   * alone, in real mode. */
#ifdef __DPMI__
  const unsigned need = 0;
#else
  const unsigned need = 4;
#endif
  c = run_child("spin", "12");
  unsigned seen = 0;
  unsigned short last = ticks();
  int st = 0, r;
  while ((r = waitpid(c, &st, WNOHANG)) == 0)
    if (ticks() != last) {
      last = ticks();
      seen++;
    }
  check("exec-parallel", r == c && WIFEXITED(st) && WEXITSTATUS(st) == 7 &&
                             seen >= need);

  /* The program reads its standard input from a pipe to the end. */
  int fd[2];
  if (pipe(fd) == 0) {
    fflush(stdout);
    c = fork();
    if (c == 0) {
      dup2(fd[0], 0);
      close(fd[0]);
      close(fd[1]);
      execl(CHILD, "EXECHILD", "count", (char *)NULL);
      _exit(127);
    }
    close(fd[0]);
    static char b[300];
    memset(b, 'x', sizeof b);
    int ok = 1;
    for (int k = 0; k < 10; k++)
      ok &= write(fd[1], b, sizeof b) == (int)sizeof b;
    close(fd[1]);
    check("exec-pipe", ok && exit_code(c) == 30);
  } else {
    check("exec-pipe", 0);
  }

  /* posix_spawn: standard output of the program goes to a pipe. */
  if (pipe(fd) == 0) {
    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_adddup2(&fa, fd[1], 1);
    posix_spawn_file_actions_addclose(&fa, fd[0]);
    posix_spawn_file_actions_addclose(&fa, fd[1]);
    char *argv[] = {"EXECHILD", "echo", "hello", NULL};
    pid_t p = 0;
    fflush(stdout);
    int err = posix_spawn(&p, CHILD, &fa, NULL, argv, environ);
    posix_spawn_file_actions_destroy(&fa);
    close(fd[1]);
    char got[16];
    int n = 0, k;
    while (n < (int)sizeof got - 1 && (k = read(fd[0], got + n, sizeof got - 1 - n)) > 0)
      n += k;
    got[n] = 0;
    close(fd[0]);
    check("posix-spawn", err == 0 && p > 0 && !strcmp(got, "hello") &&
                             exit_code(p) == 0);
  } else {
    check("posix-spawn", 0);
  }

  /* spawn with P_NOWAIT returns the process ID at once. */
  fflush(stdout);
  c = spawnl(P_NOWAIT, CHILD, "EXECHILD", "exit", "5", (char *)NULL);
  check("spawn-nowait", c > 0 && exit_code(c) == 5);

  /* A signal ends a child that runs a program in its place. In 32-bit
   * DOS no other process runs while the program runs, so none can send
   * the signal. */
#ifndef __DPMI__
  c = run_child("spin", "2000");
  unsigned short t = ticks();
  while ((unsigned short)(ticks() - t) < 4)
    sched_yield();
  st = 0;
  check("exec-kill", c > 0 && kill(c, SIGTERM) == 0 && waitpid(c, &st, 0) == c &&
                         WIFSIGNALED(st) && WTERMSIG(st) == SIGTERM);
#endif

  /* A program that is not there. */
  char *argv[] = {"NOPE", NULL};
  pid_t p = 0;
  check("spawn-enoent", posix_spawn(&p, "NOPE.EXE", NULL, NULL, argv, environ) == ENOENT);

  printf(failed ? "SOME FAILED\n" : "ALL PASSED\n");
  return failed;
}
