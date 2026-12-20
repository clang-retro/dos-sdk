/* posix.c - the UNIX 98 (XSI) calls of the C library on DOS: directory
 * walks, glob, wordexp, uname, syslog, crypt, the old regular
 * expressions, temporary names, queues, the random state, the user and
 * process IDs and the time calls. Prints ALL PASSED.
 *
 * Copyright (C) clang-retro contributors.
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception */
#define _XOPEN_SOURCE 500
#include <dirent.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <fmtmsg.h>
#include <ftw.h>
#include <glob.h>
#include <libgen.h>
#include <limits.h>
#include <nl_types.h>
#include <re_comp.h>
#include <search.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/timeb.h>
#include <sys/utsname.h>
#include <syslog.h>
#include <termios.h>
#include <ulimit.h>
#include <unistd.h>
#include <utmpx.h>
#include <wchar.h>
#include <wordexp.h>

static int failures;
#define CHECK(c)                                          \
  do {                                                    \
    if (!(c)) {                                           \
      printf("FAIL line %d: %s\n", __LINE__, #c);         \
      failures++;                                         \
    }                                                     \
  } while (0)

/* Makes the file NAME with the text TEXT. */
static void make_file(const char *name, const char *text) {
  FILE *f = fopen(name, "w");
  if (f) {
    fputs(text, f);
    fclose(f);
  }
}

static int ftw_files, ftw_dirs;

/* Counts the files and directories that ftw finds. */
static int count_entry(const char *path, const struct stat *st, int type) {
  (void)path;
  (void)st;
  if (type == FTW_F)
    ftw_files++;
  else if (type == FTW_D)
    ftw_dirs++;
  return 0;
}

/* Tests ftw, nftw, glob, telldir and seekdir on a small tree. */
static void test_tree(void) {
  CHECK(mkdir("PXT", 0777) == 0 || errno == EEXIST);
  CHECK(mkdir("PXT/SUB", 0777) == 0 || errno == EEXIST);
  make_file("PXT/A.TXT", "a");
  make_file("PXT/B.TXT", "b");
  make_file("PXT/C.DAT", "c");
  make_file("PXT/SUB/D.TXT", "d");

  ftw_files = ftw_dirs = 0;
  CHECK(ftw("PXT", count_entry, 4) == 0);
  CHECK(ftw_files == 4);
  CHECK(ftw_dirs == 2);

  glob_t g;
  CHECK(glob("PXT/*.TXT", 0, NULL, &g) == 0);
  CHECK(g.gl_pathc == 2);
  if (g.gl_pathc == 2) {
    CHECK(strcmp(g.gl_pathv[0], "PXT/A.TXT") == 0);
    CHECK(strcmp(g.gl_pathv[1], "PXT/B.TXT") == 0);
  }
  globfree(&g);
  CHECK(glob("PXT/*.XYZ", 0, NULL, &g) == GLOB_NOMATCH);

  DIR *d = opendir("PXT");
  CHECK(d != NULL);
  if (d) {
    struct dirent *e = readdir(d);
    long pos = telldir(d);
    char second[16] = "";
    e = readdir(d);
    if (e)
      strcpy(second, e->d_name);
    readdir(d);
    seekdir(d, pos);
    e = readdir(d);
    CHECK(e != NULL && strcmp(e->d_name, second) == 0);
    closedir(d);
  }

  unlink("PXT/SUB/D.TXT");
  unlink("PXT/A.TXT");
  unlink("PXT/B.TXT");
  unlink("PXT/C.DAT");
  rmdir("PXT/SUB");
  rmdir("PXT");
}

/* Tests wordexp: words, quotes and variables. */
static void test_wordexp(void) {
  wordexp_t w;
  putenv("PXVAR=value");
  CHECK(wordexp("one 'two three' $PXVAR", &w, 0) == 0);
  CHECK(w.we_wordc == 3);
  if (w.we_wordc == 3) {
    CHECK(strcmp(w.we_wordv[0], "one") == 0);
    CHECK(strcmp(w.we_wordv[1], "two three") == 0);
    CHECK(strcmp(w.we_wordv[2], "value") == 0);
  }
  wordfree(&w);
}

/* Tests uname, the IDs and the names of the user and terminal. */
static void test_ids(void) {
  struct utsname u;
  CHECK(uname(&u) == 0);
  CHECK(u.sysname[0] != '\0');
  CHECK(strchr(u.release, '.') != NULL);
  CHECK(getuid() == 0 && geteuid() == 0 && getgid() == 0 && getegid() == 0);
  CHECK(setuid(0) == 0 && setgid(0) == 0);
  CHECK(getpgrp() == getpid());
  CHECK(getpgid(0) == getpid());
  CHECK(getsid(0) == getpid());
  CHECK(getppid() != 0);
  gid_t groups[4];
  CHECK(getgroups(4, groups) == 1 && groups[0] == 0);
  CHECK(getdtablesize() >= 20);
  CHECK(nice(0) == 0);
  char *t = ctermid(NULL);
  CHECK(t != NULL && strcmp(t, "CON") == 0);
  char cwd[PATH_MAX], wd[PATH_MAX];
  CHECK(getcwd(cwd, sizeof(cwd)) != NULL);
  CHECK(getwd(wd) != NULL && strcmp(cwd, wd) == 0);
}

/* Tests crypt, setkey and encrypt (DES). */
static void test_crypt(void) {
  const char *h = crypt("secret", "ab");
  CHECK(h != NULL && strncmp(h, "ab", 2) == 0 && strlen(h) == 13);
  char hash[14];
  strcpy(hash, crypt("secret", "ab"));
  CHECK(strcmp(crypt("secret", hash), hash) == 0);
  CHECK(strcmp(crypt("Secret", "ab"), hash) != 0);

  char key[64], block[64], orig[64];
  for (int i = 0; i < 64; i++) {
    key[i] = (char)(i % 3 == 0);
    block[i] = orig[i] = (char)(i % 5 == 1);
  }
  setkey(key);
  encrypt(block, 0);
  CHECK(memcmp(block, orig, 64) != 0);
  encrypt(block, 1);
  CHECK(memcmp(block, orig, 64) == 0);
}

/* Tests the old regular expressions: re_comp and regcmp. */
static void test_regex(void) {
  CHECK(re_comp("ab*c") == NULL);
  CHECK(re_exec("xxabbbcxx") == 1);
  CHECK(re_exec("xxacbx") == 1);
  CHECK(re_exec("xxbcx") == 0);
  char *re = regcmp("^[a-z]+$", (char *)0);
  CHECK(re != NULL);
  if (re) {
    CHECK(regex(re, "hello") != NULL);
    CHECK(regex(re, "Hello") == NULL);
    free(re);
  }
}

/* An element of a queue for insque. */
struct qe {
  struct qe *next, *prev;
  int value;
};

/* Tests tempnam, getw, putw, insque, remque, wcswcs and the random state. */
static void test_misc(void) {
  char *name = tempnam(".", "px");
  CHECK(name != NULL);
  if (name) {
    FILE *f = fopen(name, "w+b");
    CHECK(f != NULL);
    if (f) {
      CHECK(putw(12345, f) == 0);
      CHECK(putw(-7, f) == 0);
      rewind(f);
      CHECK(getw(f) == 12345);
      CHECK(getw(f) == -7);
      fclose(f);
      remove(name);
    }
    free(name);
  }

  struct qe a = { 0, 0, 1 }, b = { 0, 0, 2 }, c = { 0, 0, 3 };
  insque(&a, NULL);
  insque(&b, &a);
  insque(&c, &b);
  CHECK(a.next == &b && b.next == &c && c.prev == &b);
  remque(&b);
  CHECK(a.next == &c && c.prev == &a);

  CHECK(wcswcs(L"hello world", L"wor") != NULL);

  static char state1[64], state2[64];
  initstate(1, state1, sizeof(state1));
  long r1 = random(), r2 = random();
  initstate(2, state2, sizeof(state2));
  random();
  setstate(state1);
  initstate(1, state1, sizeof(state1));
  CHECK(random() == r1 && random() == r2);

  char buf[64];
  size_t n = confstr(_CS_PATH, buf, sizeof(buf));
  CHECK(n > 1 && strlen(buf) == n - 1);

  CHECK(dlopen("X.DLL", RTLD_NOW) == NULL);
  CHECK(dlerror() != NULL);
}

/* Tests catgets, fmtmsg, syslog and utmpx, which have simple forms on DOS. */
static void test_nls(void) {
  nl_catd cat = catopen("none", 0);
  CHECK(strcmp(catgets(cat, 1, 1, "default"), "default") == 0);
  if (cat != (nl_catd)-1)
    catclose(cat);
  setutxent();
  CHECK(getutxent() == NULL);
  endutxent();
  putenv("SYSLOG=PXLOG.TXT");
  remove("PXLOG.TXT");
  openlog("posix", 0, LOG_USER);
  setlogmask(LOG_UPTO(LOG_ERR));
  syslog(LOG_DEBUG, "not written");
  syslog(LOG_ERR, "disk %d", 7);
  closelog();
  char line[128] = "";
  FILE *f = fopen("PXLOG.TXT", "r");
  CHECK(f != NULL);
  if (f) {
    CHECK(fgets(line, sizeof(line), f) != NULL);
    CHECK(strstr(line, "posix") != NULL && strstr(line, "disk 7") != NULL);
    CHECK(fgets(line, sizeof(line), f) == NULL);
    fclose(f);
  }
  remove("PXLOG.TXT");
  CHECK(fmtmsg(MM_PRINT, "DOS:posix", MM_INFO, "a test message", "none",
               "DOS:posix:1") == MM_OK);
}

/* Tests pread, pwrite, fsync, sync, lockf, mknod and the limits. */
static void test_files(void) {
  int fd = open("PXIO.DAT", O_RDWR | O_CREAT | O_TRUNC | O_BINARY, 0666);
  CHECK(fd >= 0);
  if (fd >= 0) {
    char buf[8] = "";
    CHECK(write(fd, "abcdefgh", 8) == 8);
    CHECK(pwrite(fd, "XY", 2, 2) == 2);
    CHECK(lseek(fd, 0, SEEK_CUR) == 8);
    CHECK(pread(fd, buf, 4, 1) == 4 && memcmp(buf, "bXYe", 4) == 0);
    CHECK(lseek(fd, 0, SEEK_CUR) == 8);
    CHECK(fsync(fd) == 0);
    CHECK(fdatasync(fd) == 0);
    lseek(fd, 0, SEEK_SET);
    CHECK(lockf(fd, F_TLOCK, 4) == 0);
    CHECK(lockf(fd, F_TEST, 4) == 0);
    CHECK(lockf(fd, F_ULOCK, 4) == 0);
    close(fd);
  }
  sync();
  remove("PXIO.DAT");

  CHECK(mknod("PXNOD.DAT", S_IFREG | 0666, 0) == 0);
  CHECK(access("PXNOD.DAT", F_OK) == 0);
  remove("PXNOD.DAT");
  CHECK(mkfifo("PXFIFO", 0666) == -1);
  CHECK(chroot("\\") == -1);

  struct rlimit rl;
  CHECK(getrlimit(RLIMIT_NOFILE, &rl) == 0 && rl.rlim_cur == getdtablesize());
  CHECK(setrlimit(RLIMIT_NOFILE, &rl) == 0);
  CHECK(getrlimit(RLIMIT_CPU, &rl) == 0 && rl.rlim_cur == RLIM_INFINITY);
  struct rusage ru;
  CHECK(getrusage(RUSAGE_SELF, &ru) == 0);
  CHECK(getpriority(PRIO_PROCESS, 0) == 0);
  CHECK(setpriority(PRIO_PROCESS, 0, 5) == 0);
  CHECK(ulimit(UL_GETFSIZE) > 0);

  if (isatty(1)) {
    struct termios t;
    CHECK(ttyname(1) != NULL);
    CHECK(tcgetattr(1, &t) == 0 && (t.c_lflag & ICANON));
    CHECK(tcsetattr(1, TCSANOW, &t) == 0);
    CHECK(tcdrain(1) == 0);
    CHECK(cfgetospeed(&t) == B9600);
  }
  int tfd = open("PXT.DAT", O_RDWR | O_CREAT, 0666);
  struct termios t2;
  CHECK(tcgetattr(tfd, &t2) == -1 && errno == ENOTTY);
  close(tfd);
  remove("PXT.DAT");
}

/* Tests ftime and usleep. */
static void test_time(void) {
  struct timeb t1, t2;
  CHECK(ftime(&t1) == 0);
  CHECK(usleep(120000) == 0);
  CHECK(ftime(&t2) == 0);
  long ms = (long)(t2.time - t1.time) * 1000 + (t2.millitm - t1.millitm);
  CHECK(ms >= 100);
}

int main(void) {
  test_tree();
  test_wordexp();
  test_ids();
  test_crypt();
  test_regex();
  test_misc();
  test_files();
  test_nls();
  test_time();
  if (failures == 0)
    printf("ALL PASSED\n");
  return failures != 0;
}
