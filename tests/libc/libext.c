/* The library extensions of the old compilers: the heap checks of
 * <malloc.h> and <alloc.h>, the based heaps, and the string, number,
 * path, <float.h>, <math.h> and <search.h> extensions. It runs in emu2.
 *
 * Copyright (c) 2026 clang-retro contributors
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#include <alloc.h>
#include <dir.h>
#include <dos.h>
#include <errno.h>
#include <fcntl.h>
#include <float.h>
#include <io.h>
#include <malloc.h>
#include <math.h>
#include <search.h>
#include <share.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/timeb.h>
#include <time.h>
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

/* The heap checks and walks of Microsoft C and Borland C. */
static void
test_heap(void)
{
    char *a = malloc(100), *b = malloc(200), *c = malloc(50);
    CHECK(a && b && c);
    free(b);
    CHECK(_heapchk() == _HEAPOK);
    CHECK(_heapset(0x55) == _HEAPOK);
    /* The walk finds the three blocks, and b is free. */
    struct _heapinfo hi = { NULL, 0, 0 };
    int              seen = 0, r;
    while ((r = _heapwalk(&hi)) == _HEAPOK) {
        if ((char *)hi._pentry == a)
            seen |= hi._useflag == _USEDENTRY ? 1 : 0;
        if ((char *)hi._pentry == b)
            seen |= hi._useflag == _FREEENTRY ? 2 : 0;
        if ((char *)hi._pentry == c)
            seen |= hi._useflag == _USEDENTRY ? 4 : 0;
    }
    CHECK(r == _HEAPEND && seen == 7);
    CHECK(heapcheck() == _HEAPOK && heapcheckfree(0x55) == _HEAPOK);
    CHECK(heapchecknode(a) == _USEDENTRY && heapchecknode(b) == _FREEENTRY);
    CHECK(heapchecknode(a + 1) == _BADNODE);
    CHECK(heapfillfree(0x66) == _HEAPOK && heapcheckfree(0x55) == _BADVALUE);
    struct heapinfo bhi = { NULL, 0, 0 };
    int             n = 0;
    while (heapwalk(&bhi) == _HEAPOK)
        n++;
    CHECK(n >= 3);
    /* a grows into the free block of b, and shrinks again. */
    CHECK(_expand(a, 250) == a && _msize(a) >= 250);
    CHECK(_expand(a, 20) == a && _msize(a) < 250);
    CHECK(_expand(c, 30000U) == NULL || _msize(c) >= 30000U);
    free(a);
    free(c);
    CHECK(_heapmin() == 0 && _heapchk() != _HEAPBADNODE);

    CHECK(_nheapchk() == _HEAPOK || _nheapchk() == _HEAPEMPTY);
    CHECK(_freect(100) > 0 && _memavl() >= 100 && _memmax() >= 100);
    CHECK(_memmax() <= _memavl());
    CHECK(stackavail() > 256);
    char *s = alloca(100);
    s[99] = 1;
    CHECK(stackavail() > 100);

    /* The far heap. */
    char __far *f1 = _fmalloc(1000);
    char __far *f2 = _fmalloc(10);
    CHECK(f1 && f2);
    _ffree(f1);
    CHECK(_fheapchk() == _HEAPOK && _fheapset(0) == _HEAPOK);
    hi._pentry = NULL;
    n = 0;
    while (_fheapwalk(&hi) == _HEAPOK)
        n += (void __far *)hi._pentry == (void __far *)f2 && hi._useflag == _USEDENTRY;
    CHECK(n == 1);
    CHECK(_fexpand(f2, 20) == f2);
    CHECK(farheapcheck() == _HEAPOK && farheapchecknode(f2) == _USEDENTRY);
    struct farheapinfo fhi = { NULL, 0, 0 };
    CHECK(farheapwalk(&fhi) == _HEAPOK && fhi.size > 0);
    _ffree(f2);
    CHECK(_fheapmin() == 0);

    /* A based heap. */
    _segment seg = _bheapseg(1024);
    CHECK(seg != _NULLSEG);
    void __near *p = _bmalloc(seg, 100), *q = _bcalloc(seg, 10, 10);
    CHECK(p != _NULLOFF && q != _NULLOFF && _bmsize(seg, p) >= 100);
    CHECK(((char __far *)MK_FP(seg, q))[50] == 0);
    _fstrcpy((char __far *)MK_FP(seg, p), "based");
    p = _brealloc(seg, p, 300);
    CHECK(p != _NULLOFF && !_fstrcmp((char __far *)MK_FP(seg, p), "based"));
    CHECK(_bheapchk(seg) == _HEAPOK && _bheapset(seg, 0) == _HEAPOK);
    hi._pentry = NULL;
    n = 0;
    while (_bheapwalk(seg, &hi) == _HEAPOK)
        n += hi._useflag == _USEDENTRY;
    CHECK(n == 2);
    _bfree(seg, q);
    CHECK(_bexpand(seg, p, 10) == p);
    CHECK(_bheapmin(seg) == 0 && _bheapchk(seg) == _HEAPOK);
    CHECK(_bmalloc(seg, 2000) == _NULLOFF);
    CHECK(_bfreeseg(seg) == 0);
}

/* Compare two ints, for lfind and lsearch. */
static int
cmp_int(const void *a, const void *b)
{
    return *(const int *)a - *(const int *)b;
}

static int exit_order;

/* An onexit function: it runs before the atexit function below. */
static int
on_exit_fn(void)
{
    exit_order = exit_order * 10 + 2;
    return 0;
}

/* An atexit function: it prints the result last. */
static void
at_exit_fn(void)
{
    exit_order = exit_order * 10 + 1;
    fputs(exit_order == 21 && !failed ? "ALL PASSED\n" : "FAILED\n", stdout);
}

/* The string, number, path, float.h, math.h and search.h extensions. */
static void
test_ext(void)
{
    char s[32];
    CHECK(stricmp("Hello", "hELLO") == 0 && strcmpi("a", "B") < 0);
    CHECK(strnicmp("ABCx", "abcy", 3) == 0);
    CHECK(memicmp("AbC", "aBc", 3) == 0);
    strcpy(s, "abcd");
    CHECK(!strcmp(strrev(s), "dcba"));
    CHECK(!strcmp(strnset(s, 'x', 2), "xxba"));
    CHECK(!strcmp(strset(s, 'y'), "yyyy"));
    char src[4] = "dat", dst[4];
    movedata(FP_SEG((char __far *)src), FP_OFF((char __far *)src), FP_SEG((char __far *)dst),
             FP_OFF((char __far *)dst), 4);
    CHECK(!strcmp(dst, "dat"));

    CHECK(!strcmp(ltoa(-12345L, s, 10), "-12345") && !strcmp(ultoa(0xabcdUL, s, 16), "abcd"));
    CHECK(!strcmp(ltoa(-1L, s, 16), "ffffffff"));
    CHECK(_rotl(0x8001, 1) == 0x0003 && _rotr(0x0003, 1) == 0x8001);
    CHECK(_lrotl(0x80000001UL, 4) == 0x00000018UL && _lrotr(0x18UL, 4) == 0x80000001UL);
    CHECK(max(3, 7) == 7 && min(3, 7) == 3);
    randomize();
    (void)rand();

    char path[_MAX_PATH], drv[_MAX_DRIVE], dir[_MAX_DIR], name[_MAX_FNAME], ext[_MAX_EXT];
    _makepath(path, "c", "\\dos", "file", "txt");
    CHECK(!strcmp(path, "c:\\dos\\file.txt"));
    _splitpath("D:\\A\\B\\NAME.EXT", drv, dir, name, ext);
    CHECK(!strcmp(drv, "D:") && !strcmp(dir, "\\A\\B\\") && !strcmp(name, "NAME"));
    CHECK(!strcmp(ext, ".EXT"));
    CHECK(_fullpath(path, "X.C", sizeof(path)) && path[1] == ':' && strstr(path, "X.C"));
    FILE *fp = fopen("SEARCH.TMP", "w");
    CHECK(fp != NULL);
    fclose(fp);
    _searchenv("SEARCH.TMP", "PATH", path);
    CHECK(strstr(path, "SEARCH.TMP") != NULL);
    _searchenv("NOSUCH.$$$", "PATH", path);
    CHECK(path[0] == 0);
    unlink("SEARCH.TMP");

    unsigned cw = _control87(0, 0);
    CHECK(_control87(_RC_CHOP, _MCW_RC) == ((cw & ~_MCW_RC) | _RC_CHOP));
    _fpreset();
    CHECK((_control87(0, 0) & _MCW_RC) == _RC_NEAR);
    (void)_clear87();
    CHECK(_status87() == 0);

    struct _complex z = { 3.0, 4.0 };
    CHECK(cabs(z) == 5.0);

    int    arr[8] = { 5, 3, 9 };
    size_t nel = 3;
    int    key = 9;
    CHECK(lfind(&key, arr, &nel, sizeof(int), cmp_int) == &arr[2]);
    key = 4;
    CHECK(lfind(&key, arr, &nel, sizeof(int), cmp_int) == NULL);
    CHECK(lsearch(&key, arr, &nel, sizeof(int), cmp_int) == &arr[3] && nel == 4 && arr[3] == 4);

    /* emu2 can not set its clock. */
    time_t now = time(NULL);
    int    st = stime(&now);
    CHECK((st == 0 && time(NULL) - now < 3) || (st == -1 && errno == EINVAL));
}

/* Run the tests. The result prints at exit, after the onexit function. */
int
main(void)
{
    test_heap();
    test_ext();
    atexit(at_exit_fn);
    onexit(on_exit_fn);
    return 0;
}
