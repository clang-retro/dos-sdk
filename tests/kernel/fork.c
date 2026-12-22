/* Tests fork, _exit, exit and waitpid through the process kernel: each
 * child has its own copy of the data and the heap, the parent gets the
 * exit status of each child, WNOHANG does not wait, and a file that a
 * child closes stays open in the parent, and sched_yield gives the
 * processor to the other process. Prints "ALL PASSED". */
#include <errno.h>
#include <fcntl.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

static int value = 1;
static int failed;

/* Prints NAME with "ok" when COND holds, else with "FAILED". */
static void check(const char *name, int cond) {
  printf("%s %s\n", name, cond ? "ok" : "FAILED");
  if (!cond)
    failed = 1;
}

int main(void) {
  char *heap = malloc(32);
  strcpy(heap, "parent");
  pid_t self = getpid();
  fflush(stdout);

  /* One child that changes its copies, then ends with _exit. */
  pid_t c = fork();
  if (c < 0) {
    printf("fork: %s\n", strerror(errno));
    return 1;
  }
  if (c == 0) {
    value = 2;
    strcpy(heap, "child");
    printf("child: ppid=%d value=%d heap=%s\n", getppid() == self, value,
           heap);
    fflush(stdout);
    _exit(7);
  }
  int st = 0;
  /* The child has not run yet: the parent did not wait. */
  check("wnohang", waitpid(c, &st, WNOHANG) == 0);
  check("wait", waitpid(c, &st, 0) == c);
  check("status", WIFEXITED(st) && WEXITSTATUS(st) == 7);
  check("data", value == 1 && strcmp(heap, "parent") == 0);
  check("pid", getpid() == self);

  /* Three children that write to one file, close it and end with exit. */
  FILE *f = fopen("LOG.TXT", "w");
  for (int i = 0; i < 3; i++) {
    fflush(f);
    fflush(stdout);
    pid_t k = fork();
    if (k == 0) {
      fprintf(f, "child %d\n", i);
      fclose(f);
      exit(10 + i);
    }
  }
  int sum = 0, n = 0;
  pid_t k;
  while ((k = waitpid(-1, &st, 0)) > 0) {
    sum += WEXITSTATUS(st);
    n++;
  }
  check("wait-any", n == 3 && sum == 33);
  check("echild", k < 0 && errno == ECHILD);
  check("file-open", fprintf(f, "parent\n") > 0 && fclose(f) == 0);
  f = fopen("LOG.TXT", "r");
  char line[32];
  int lines = 0;
  while (f && fgets(line, sizeof line, f))
    lines++;
  if (f)
    fclose(f);
  check("file-lines", lines == 4);

  /* Parent and child take turns: each writes a letter, then yields. The
   * two share the file offset, so the file shows the order. */
  int fd = open("TURNS.TXT", O_WRONLY | O_CREAT | O_TRUNC, 0666);
  fflush(stdout);
  c = fork();
  const char *me = c == 0 ? "c" : "p";
  for (int i = 0; i < 3; i++) {
    write(fd, me, 1);
    sched_yield();
  }
  close(fd);
  if (c == 0)
    _exit(0);
  waitpid(c, &st, 0);
  char turns[8] = {0};
  fd = open("TURNS.TXT", O_RDONLY);
  read(fd, turns, sizeof turns - 1);
  close(fd);
  check("yield", strcmp(turns, "pcpcpc") == 0);

  if (!failed)
    printf("ALL PASSED\n");
  return failed;
}
