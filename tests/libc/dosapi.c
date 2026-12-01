/* The DOS headers of the old compilers: <bios.h>, <direct.h>, <dir.h>,
 * <process.h>, <alloc.h> and <mem.h>. The program runs itself as a child
 * with spawn, and checks the exit code.
 *
 * Copyright (c) 2026 clang-retro contributors
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#include <alloc.h>
#include <bios.h>
#include <dir.h>
#include <direct.h>
#include <dos.h>
#include <errno.h>
#include <mem.h>
#include <process.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int failed;

/* Report a check that failed, with its line. */
static void
check(int ok, const char *what, int line)
{
    if (!ok) {
        printf("FAIL line %d: %s\n", line, what);
        failed = 1;
    }
}
#define CHECK(x) check((x) != 0, #x, __LINE__)

/* The BIOS services that work in an emulator. */
static void
test_bios(void)
{
    unsigned kb = _bios_memsize();
    CHECK(kb >= 64 && kb <= 640);
    CHECK(biosmemory() == (int)kb);
    long t1 = biostime(0, 0L), t2;
    _bios_timeofday(_TIME_GETCLOCK, &t2);
    CHECK(t1 >= 0 && t2 >= t1 && t2 - t1 < 1000);
    (void)_bios_equiplist();
    (void)bioskey(1);
}

/* fnsplit, fnmerge, the drives and the directories. */
static void
test_dir(void)
{
    char drive[MAXDRIVE], dir[MAXDIR], name[MAXFILE], ext[MAXEXT], path[MAXPATH];
    int  f = fnsplit("C:\\DOS\\SUB\\FILE*.TXT", drive, dir, name, ext);
    CHECK(f == (DRIVE | DIRECTORY | FILENAME | EXTENSION | WILDCARDS));
    CHECK(!strcmp(drive, "C:") && !strcmp(dir, "\\DOS\\SUB\\"));
    CHECK(!strcmp(name, "FILE*") && !strcmp(ext, ".TXT"));
    f = fnsplit("NAME", drive, dir, name, ext);
    CHECK(f == FILENAME && !*drive && !*dir && !strcmp(name, "NAME") && !*ext);
    fnmerge(path, "D:", "\\A\\B", "X", "C");
    CHECK(!strcmp(path, "D:\\A\\B\\X.C"));

    int d = getdisk();
    CHECK(d >= 0 && d < 26);
    CHECK(_getdrive() == d + 1);
    CHECK(setdisk(d) > d);
    CHECK(_chdrive(d + 1) == 0);

    char cwd[MAXPATH], cur[MAXDIR + 1], *dc;
    CHECK(getcwd(cwd, sizeof(cwd)) != NULL);
    CHECK(getcurdir(0, cur) == 0);
    CHECK(!strcmp(cwd + 3, cur));
    dc = _getdcwd(0, NULL, 0);
    CHECK(dc && !strcmp(dc, cwd));
    free(dc);

    /* mkdir with one argument (DOS) and with two (POSIX). */
    CHECK(mkdir("DAPI1") == 0);
    CHECK(mkdir("DAPI2", 0777) == 0);
    FILE *fp = fopen("DAPI1\\F.TXT", "w");
    CHECK(fp != NULL);
    if (fp) {
        fputs("hello", fp);
        fclose(fp);
    }
    struct ffblk ff;
    CHECK(findfirst("DAPI1\\*.*", &ff, 0) == 0);
    CHECK(!strcmp(ff.ff_name, "F.TXT") && ff.ff_fsize == 5);
    CHECK(findnext(&ff) == -1 && errno == ENOENT);
    CHECK(findfirst("DAPI?", &ff, FA_DIREC) == 0 && (ff.ff_attrib & FA_DIREC));
    CHECK(findnext(&ff) == 0 && (ff.ff_attrib & FA_DIREC));
    CHECK(findfirst("NOSUCH.*", &ff, 0) == -1);
    CHECK(chdir("DAPI1") == 0);
    CHECK(searchpath("F.TXT") != NULL);
    CHECK(searchpath("NOSUCH.TXT") == NULL);
    CHECK(chdir("..") == 0);
    CHECK(unlink("DAPI1\\F.TXT") == 0);
    CHECK(rmdir("DAPI1") == 0 && rmdir("DAPI2") == 0);
}

/* The far heap of <alloc.h> and the blocks of <mem.h>. */
static void
test_mem(void)
{
    char a[16], b[16];
    setmem(a, sizeof(a), 'x');
    CHECK(a[0] == 'x' && a[15] == 'x');
    movmem("Hello", b, 6);
    CHECK(!strcmp(b, "Hello"));
    CHECK(memicmp("HeLLo", "hello", 5) == 0 && memicmp("a", "b", 1) < 0);

    char __far *p = farmalloc(1000);
    CHECK(p != NULL);
    if (p) {
        _fmemset(p, 7, 1000);
        movedata(FP_SEG(p), FP_OFF(p), FP_SEG((char __far *)a), FP_OFF((char __far *)a), 4);
        CHECK(a[0] == 7 && a[3] == 7 && a[4] == 'x');
        p = farrealloc(p, 2000);
        CHECK(p != NULL && p[999] == 7);
        farfree(p);
    }
    CHECK(farmalloc(70000UL) == NULL);
    CHECK(farcoreleft() > 0);
    (void)coreleft();
}

/* Run this program as a child: P_WAIT returns its exit code. */
static void
test_spawn(const char *self)
{
    int r = spawnl(P_WAIT, self, self, "child", "two words", "q\"uote", NULL);
    CHECK(r == 42);
    char *argv[] = { (char *)self, "child", "two words", "q\"uote", NULL };
    char *envp[] = { "DAPI=yes", NULL };
    CHECK(spawnve(P_WAIT, self, argv, envp) == 43);
    CHECK(spawnl(P_NOWAIT, self, self, NULL) == -1 && errno == EINVAL);
    CHECK(spawnl(P_WAIT, "NOSUCH.EXE", "NOSUCH", NULL) == -1 && errno == ENOENT);
}

/* The child: check the arguments, and return 42, or 43 with DAPI=yes. */
static int
child(int argc, char **argv)
{
    if (argc != 4 || strcmp(argv[2], "two words") || strcmp(argv[3], "q\"uote"))
        return 1;
    const char *e = getenv("DAPI");
    return e && !strcmp(e, "yes") ? 43 : 42;
}

/* Run the tests, or be the child. */
int
main(int argc, char **argv)
{
    if (argc > 1 && !strcmp(argv[1], "child"))
        return child(argc, argv);
    test_bios();
    test_dir();
    test_mem();
    test_spawn(argv[0]);
    _cexit();
    puts(failed ? "FAILED" : "ALL PASSED");
    return failed;
}
