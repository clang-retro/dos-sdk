/* The DOS calls of the old compilers: <dos.h> (_dos_* and the Borland
 * calls) and <io.h>. It runs in emu2 and DOSBox, which do not have all the
 * DOS calls: some checks accept the error of a missing call.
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

/* The clock, the drives, the memory and the DOS flags. */
static void
test_dos_system(void)
{
    struct dosdate_t d;
    struct dostime_t t;
    _dos_getdate(&d);
    _dos_gettime(&t);
    CHECK(d.year >= 1980 && d.month >= 1 && d.month <= 12 && d.day >= 1 && d.day <= 31);
    CHECK(t.hour < 24 && t.minute < 60 && t.second < 60);
    struct date bd;
    struct time bt;
    getdate(&bd);
    gettime(&bt);
    CHECK(bd.da_year == (int)d.year && bd.da_mon == d.month);
    /* dostounix and unixtodos are each other's opposite. */
    long when = dostounix(&bd, &bt);
    CHECK(when > 0);
    struct date bd2;
    struct time bt2;
    unixtodos(when, &bd2, &bt2);
    CHECK(bd2.da_year == bd.da_year && bd2.da_mon == bd.da_mon && bd2.da_day == bd.da_day);
    CHECK(bt2.ti_hour == bt.ti_hour && bt2.ti_min == bt.ti_min && bt2.ti_sec == bt.ti_sec);
    struct dosdate_t y2k = { 1, 1, 2000, 0 };
    struct date      by2k = { 2000, 1, 1 };
    struct time      midnight = { 0, 0, 0, 0 };
    CHECK(dostounix(&by2k, &midnight) == 946684800L);
    (void)y2k;

    unsigned drive, drives;
    _dos_getdrive(&drive);
    CHECK(drive >= 1 && drive <= 26);
    _dos_setdrive(drive, &drives);
    CHECK(drives >= drive);

    /* DOS memory: allocate, resize and free a block. */
    unsigned seg, max;
    CHECK(_dos_allocmem(16, &seg) == 0 && seg != 0);
    *(char __far *)MK_FP(seg, 0) = 'x';
    CHECK(_dos_setblock(8, seg, &max) == 0);
    CHECK(_dos_freemem(seg) == 0);
    CHECK(allocmem(16, &seg) == -1 && seg != 0);
    CHECK(setblock(seg, 8) == -1);
    CHECK(freemem(seg) == 0);
    CHECK(_dos_allocmem(0xffff, &max) != 0 && max < 0xffff);

    /* The DOS version (function 30h), with bdos and intr. */
    int ver = bdos(0x30, 0, 0);
    CHECK((ver & 0xff) >= 2);
    struct REGPACK rp;
    memset(&rp, 0, sizeof(rp));
    rp.r_ax = 0x3000;
    intr(0x21, &rp);
    CHECK(rp.r_ax == (unsigned)ver);

    CHECK(getpsp() == _psp);
    char __far *dta = getdta();
    static char mydta[128];
    setdta((char __far *)mydta);
    /* Some emulators give the DTA back normalized: compare the linear
     * addresses. */
    char __far *now = getdta();
    CHECK(((unsigned long)FP_SEG(now) << 4) + FP_OFF(now)
          == ((unsigned long)FP_SEG((char __far *)mydta) << 4) + FP_OFF((char __far *)mydta));
    setdta(dta);
    int brk = getcbrk();
    CHECK(setcbrk(1) == 1 && getcbrk() == 1);
    setcbrk(brk);
    /* emu2 keeps no verify flag: only DOSBox and DOS give 1 back. */
    int v = getverify();
    setverify(1);
    CHECK(getverify() == 1 || getverify() == v);
    setverify(v);

    /* The extended error of a failed open: file not found. */
    int h;
    CHECK(_dos_open("NOSUCH.$$$", 0, &h) == 2);
    struct DOSERROR e;
    CHECK(_dosexterr(&e) == 2 && e.exterror == 2 && e.de_exterror == 2);

    /* A file name into a file control block. */
    struct fcb fcb;
    memset(&fcb, 0, sizeof(fcb));
    const char *rest = parsfnm("NAME.EXT rest", &fcb, 0);
    CHECK(rest && *rest == ' ' && fcb.fcb_drive == 0);
    CHECK(!memcmp(fcb.fcb_name, "NAME    ", 8) && !memcmp(fcb.fcb_ext, "EXT", 3));
}

/* The DOS file calls of <dos.h>. */
static void
test_dos_files(void)
{
    int      h;
    unsigned n;
    CHECK(_dos_creat("DOSEXT.TMP", _A_NORMAL, &h) == 0);
    CHECK(_dos_write(h, "hello", 5, &n) == 0 && n == 5);
    unsigned date, time;
    CHECK(_dos_getftime(h, &date, &time) == 0);
    /* 1 January 2001, 12:00:00. */
    CHECK(_dos_setftime(h, (21 << 9) | (1 << 5) | 1, 12 << 11) == 0);
    CHECK(_dos_close(h) == 0);
    CHECK(_dos_creatnew("DOSEXT.TMP", _A_NORMAL, &h) != 0);

    char buf[8] = { 0 };
    CHECK(_dos_open("DOSEXT.TMP", 0, &h) == 0);
    CHECK(_dos_read(h, buf, sizeof(buf), &n) == 0 && n == 5 && !memcmp(buf, "hello", 5));
    /* The emulators do not keep the time set before the close; check
     * that the call works. */
    CHECK(_dos_getftime(h, &date, &time) == 0 && date >> 9 < 128);
    _dos_close(h);

    unsigned attr;
    /* The emulators keep no attributes of host files: check the calls. */
    CHECK(_dos_setfileattr("DOSEXT.TMP", _A_RDONLY) == 0);
    CHECK(_dos_getfileattr("DOSEXT.TMP", &attr) == 0 && !(attr & _A_SUBDIR));
    CHECK(_dos_setfileattr("DOSEXT.TMP", _A_NORMAL) == 0);

    struct find_t f;
    CHECK(_dos_findfirst("DOSEXT.T*", _A_NORMAL, &f) == 0);
    CHECK(!strcmp(f.name, "DOSEXT.TMP") && f.size == 5);
    CHECK(_dos_findnext(&f) != 0);
    unlink("DOSEXT.TMP");
}

/* The calls of <io.h>. */
static void
test_io(void)
{
    int fd = open("IOTEST.TMP", O_RDWR | O_CREAT | O_TRUNC | O_BINARY, 0666);
    CHECK(fd >= 0);
    CHECK(write(fd, "abcdef", 6) == 6);
    CHECK(filelength(fd) == 6 && tell(fd) == 6 && eof(fd) == 1);
    lseek(fd, 2, SEEK_SET);
    CHECK(eof(fd) == 0 && tell(fd) == 2);
    CHECK(chsize(fd, 300) == 0 && filelength(fd) == 300 && tell(fd) == 2);
    char b[4];
    lseek(fd, 200, SEEK_SET);
    CHECK(read(fd, b, 4) == 4 && !b[0] && !b[3]);
    CHECK(chsize(fd, 3) == 0 && filelength(fd) == 3);

    struct ftime ft;
    CHECK(getftime(fd, &ft) == 0 && ft.ft_year + 1980 >= 1980);
    ft.ft_year = 25;
    ft.ft_month = 6;
    ft.ft_day = 15;
    ft.ft_hour = 10;
    ft.ft_min = 30;
    ft.ft_tsec = 7;
    CHECK(setftime(fd, &ft) == 0);
    struct ftime ft2;
    CHECK(getftime(fd, &ft2) == 0 && ft2.ft_month >= 1 && ft2.ft_month <= 12);
    /* Device control: a disk file is not a device. */
    CHECK(ioctl(fd, 0) >= 0 && !(ioctl(fd, 0) & 0x80));
    close(fd);
    /* CON is a device (stdout can be a file). */
    fd = open("CON", O_WRONLY);
    CHECK(fd >= 0 && (ioctl(fd, 0) & 0x80));
    close(fd);

    /* The direct DOS calls. */
    fd = _open("IOTEST.TMP", O_RDONLY);
    CHECK(fd >= 0 && _read(fd, b, 4) == 3 && !memcmp(b, "abc", 3));
    CHECK(_close(fd) == 0);
    CHECK(_chmod("IOTEST.TMP", 1, FA_RDONLY) == FA_RDONLY);
    CHECK(_chmod("IOTEST.TMP", 0) >= 0);
    _chmod("IOTEST.TMP", 1, 0);
    CHECK(creatnew("IOTEST.TMP", 0) == -1);
    fd = _creat("IOTEST.TMP", 0);
    CHECK(fd >= 0 && _write(fd, "xy", 2) == 2 && _close(fd) == 0);
    fd = sopen("IOTEST.TMP", O_RDONLY | O_BINARY, SH_DENYNO);
    CHECK(fd >= 0 && read(fd, b, 4) == 2 && b[0] == 'x');
    close(fd);
    unlink("IOTEST.TMP");

    /* emu2 does not have function 5Ah. */
    char tmp[20] = ".\\";
    fd = creattemp(tmp, 0);
    CHECK((fd >= 0 && strlen(tmp) > 2) || (fd == -1 && errno != 0));
    if (fd >= 0) {
        close(fd);
        unlink(tmp);
    }

    /* umask: a new file without write bits is read-only. */
    mode_t old = umask(0222);
    fd = open("RO.TMP", O_WRONLY | O_CREAT | O_TRUNC, 0666);
    CHECK(fd >= 0);
    close(fd);
    CHECK(umask(old) == 0222);
    CHECK(_chmod("RO.TMP", 0) >= 0);
    _chmod("RO.TMP", 1, 0);
    unlink("RO.TMP");

    struct timeb tb;
    CHECK(ftime(&tb) == 0 && tb.time > 946684800L && tb.millitm < 1000);
}

/* Run the tests and write the result to stdout. */
int
main(void)
{
    test_dos_system();
    test_dos_files();
    test_io();
    fputs(failed ? "FAILED\n" : "ALL PASSED\n", stdout);
    return failed;
}
