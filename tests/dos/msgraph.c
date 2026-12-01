/* <graph.h> (Microsoft C graphics): modes, view coordinates, lines,
 * shapes, fills, images and text, checked with _getpixel. It needs a VGA
 * (DOSBox). Run it with its output to a file
 * (packaging/dosbox-run.sh does so).
 *
 * Copyright (c) 2026 clang-retro contributors
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#include <graph.h>
#include <stdio.h>
#include <string.h>

static FILE *out;
static int   failed;

/* Report a check that failed, with its line. */
static void
check(int ok, const char *what, int line)
{
    if (!ok) {
        fprintf(out, "FAIL line %d: %s\n", line, what);
        failed = 1;
    }
}
#define CHECK(x) check((x) != 0, #x, __LINE__)

/* The graphics checks, in 640 x 480 with 16 colors. */
static void
test_graphics(void)
{
    struct videoconfig vc;
    CHECK(_setvideomode(_VRES16COLOR) != 0);
    _getvideoconfig(&vc);
    CHECK(vc.numxpixels == 640 && vc.numypixels == 480 && vc.numcolors == 16);
    CHECK(vc.adapter == _VGA && vc.mode == _VRES16COLOR);

    /* Pixels, and the origin. */
    CHECK(_setcolor(4) >= 0 && _getcolor() == 4);
    CHECK(_setpixel(10, 10) == 0 && _getpixel(10, 10) == 4);
    _setvieworg(100, 100);
    _setcolor(2);
    _setpixel(0, 0);
    CHECK(_getpixel(0, 0) == 2 && _getpixel(-90, -90) == 4);
    struct xycoord p = _getphyscoord(5, 6);
    CHECK(p.xcoord == 105 && p.ycoord == 106);
    p = _getviewcoord(105, 106);
    CHECK(p.xcoord == 5 && p.ycoord == 6);
    _setvieworg(0, 0);

    /* Lines and the line style. */
    _setcolor(15);
    _moveto(0, 20);
    CHECK(_lineto(99, 20) != 0);
    CHECK(_getpixel(0, 20) == 15 && _getpixel(99, 20) == 15 && _getpixel(100, 20) == 0);
    p = _getcurrentposition();
    CHECK(p.xcoord == 99 && p.ycoord == 20);
    _setlinestyle(0xff00);
    _moveto(0, 22);
    _lineto(15, 22);
    CHECK(_getpixel(0, 22) == 15 && _getpixel(7, 22) == 15 && _getpixel(8, 22) == 0);
    _setlinestyle(0xffff);
    _setwritemode(_GXOR);
    _moveto(0, 20);
    _lineto(9, 20);
    CHECK(_getpixel(5, 20) == 0 && _getpixel(10, 20) == 15);
    _setwritemode(_GPSET);

    /* Rectangles and the fill mask. */
    _setcolor(1);
    CHECK(_rectangle(_GBORDER, 200, 50, 260, 90) != 0);
    CHECK(_getpixel(200, 70) == 1 && _getpixel(230, 70) == 0);
    _setcolor(3);
    _rectangle(_GFILLINTERIOR, 300, 50, 360, 90);
    CHECK(_getpixel(330, 70) == 3);
    static const unsigned char stripes[8] = { 0xff, 0, 0xff, 0, 0xff, 0, 0xff, 0 };
    _setcolor(5);
    _setfillmask(stripes);
    _rectangle(_GFILLINTERIOR, 300, 50, 360, 90);
    /* The 0 bits leave the pixels as they were. */
    CHECK(_getpixel(330, 50) == 5 && _getpixel(330, 51) == 3);
    unsigned char m[8];
    CHECK(_getfillmask(m) != 0 && m[0] == 0xff && m[1] == 0);
    _setfillmask(NULL);
    CHECK(_getfillmask(m) == 0);

    /* Ellipses, pies and polygons. */
    _setcolor(6);
    _ellipse(_GFILLINTERIOR, 400, 100, 500, 160);
    CHECK(_getpixel(450, 130) == 6 && _getpixel(401, 101) == 0);
    _setcolor(7);
    _ellipse(_GBORDER, 400, 200, 500, 260);
    CHECK(_getpixel(450, 230) == 0 && _getpixel(400, 230) == 7);
    _setcolor(9);
    CHECK(_pie(_GFILLINTERIOR, 100, 200, 200, 300, 200, 250, 150, 200) != 0);
    struct xycoord s, e, f;
    CHECK(_getarcinfo(&s, &e, &f) != 0);
    CHECK(_getpixel(170, 230) == 9 && _getpixel(130, 270) == 0);
    CHECK(_getpixel(f.xcoord, f.ycoord) == 9);
    struct xycoord tri[3] = { { 10, 400 }, { 90, 400 }, { 50, 460 } };
    _setcolor(10);
    _polygon(_GFILLINTERIOR, tri, 3);
    CHECK(_getpixel(50, 420) == 10 && _getpixel(12, 455) == 0);
    _setcolor(11);
    _rectangle(_GBORDER, 520, 400, 600, 460);
    _setcolor(12);
    CHECK(_floodfill(560, 430, 11) != 0);
    CHECK(_getpixel(560, 430) == 12 && _getpixel(600, 430) == 11 && _getpixel(610, 430) == 0);

    /* The clip region. */
    _setcliprgn(0, 0, 49, 479);
    _setcolor(13);
    _moveto(40, 300);
    _lineto(60, 300);
    CHECK(_getpixel(49, 300) == 13 && _getpixel(50, 300) == 0);
    CHECK(_setpixel(55, 310) == -1);
    _setviewport(0, 0, 639, 479);

    /* Images. */
    long n = _imagesize(300, 50, 309, 59);
    CHECK(n == 4 + 5 * 10);
    static char  buf[64];
    char __huge *img = (char __huge *)buf;
    {
        _getimage(300, 50, 309, 59, img);
        _putimage(0, 100, img, _GPSET);
        CHECK(_getpixel(0, 100) == 5 && _getpixel(0, 101) == 3);
        _putimage(0, 100, img, _GXOR);
        CHECK(_getpixel(0, 100) == 0);
    }

    /* The palette. */
    CHECK(_remappalette(1, _BRIGHTWHITE) == _BLUE);
    CHECK(_remappalette(1, _BLUE) == _BRIGHTWHITE);

    /* Text in a graphics mode: row 2, column 3 is at (16, 16). */
    _settextcolor(14);
    _settextposition(2, 3);
    _outtext("A");
    struct rccoord rc = _gettextposition();
    CHECK(rc.row == 2 && rc.col == 4);
    int lit = 0;
    for (int y = 16; y < 32; y++)
        for (int x = 16; x < 24; x++)
            lit += _getpixel(x, y) == 14;
    CHECK(lit > 10);

    /* Font text. */
    CHECK(_registerfonts("*.FON") > 0);
    CHECK(_setfont("h16w16") == 0);
    struct _fontinfo fi;
    CHECK(_getfontinfo(&fi) == 0 && fi.pixheight == 16);
    CHECK(_getgtextextent("AB") == 32);
    _moveto(300, 300);
    _setcolor(15);
    _outgtext("H");
    p = _getcurrentposition();
    CHECK(p.xcoord == 316);
    _unregisterfonts();

    CHECK(_grstatus() >= 0);
    _clearscreen(_GCLEARSCREEN);
    CHECK(_getpixel(330, 70) == 0);
}

/* The text mode checks: write and read back the screen. */
static void
test_text(void)
{
    CHECK(_setvideomode(_TEXTC80) == 25);
    _clearscreen(_GCLEARSCREEN);
    _settextwindow(5, 10, 7, 20);
    _settextcolor(14);
    _setbkcolor(1);
    _outtext("Hi\nthere");
    volatile unsigned char __far *v = (volatile unsigned char __far *)0xb8000000UL;
    CHECK(v[(4 * 80 + 9) * 2] == 'H' && v[(4 * 80 + 9) * 2 + 1] == 0x1e);
    CHECK(v[(5 * 80 + 9) * 2] == 't');
    struct rccoord rc = _gettextposition();
    CHECK(rc.row == 2 && rc.col == 6);
    _wrapon(_GWRAPOFF);
    _settextposition(3, 1);
    _outtext("0123456789ABCDEF");
    CHECK(v[(6 * 80 + 19) * 2] == 'A' && v[(6 * 80 + 20) * 2] != 'B');
    _setvideomode(_DEFAULTMODE);
}

/* Run the checks and write the result to stdout. */
int
main(void)
{
    out = stdout;
    test_graphics();
    test_text();
    fputs(failed ? "FAILED\n" : "ALL PASSED\n", out);
    return failed;
}
