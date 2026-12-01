/* The functions of <graph.h> (Microsoft C 6.0), on the drivers of
 * <graphics.h>.
 *
 * The BGI viewport is the clip region of graph.h, so the BGI functions
 * clip. A point in view coordinates goes to the BGI as the point less the
 * top left corner of the clip region, plus the origin.
 *
 * Copyright (c) 2026 clang-retro contributors
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#include "graph.h"
#include "graph-local.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static struct {
    short mode;          /* the mode that _setvideomode set, or -1 */
    short status;        /* _grstatus */
    int ox, oy;          /* the origin, in physical coordinates */
    int cl, ct, cr, cb;  /* the clip region, in physical coordinates */
    short color;
    short writemode;
    unsigned short linemask;
    unsigned char mask[8];
    unsigned char hasmask;
    short page, vpage;
    /* Text. */
    short tcolor;        /* the text color, with 16 for blink */
    long tbk;            /* the text background in a text mode */
    short r1, c1, r2, c2;/* the text window, from 1 */
    short row, col;      /* the position in the window, from 1 */
    short wrap;
    short cursor;
    short rows;          /* text rows in a graphics mode */
    /* The window of _setwindow. */
    unsigned char haswin, winvert;
    double wx1, wy1, wx2, wy2;
    /* The last arc. */
    unsigned char hasarc;
    struct xycoord arcs, arce, arcf;
    /* Font text. */
    unsigned char fonts;
    short fscale;
    short gvx, gvy;
    /* The palette of the mode. */
    long pal[256];
} M = {
    .mode = -1,
    .color = 15,
    .writemode = _GPSET,
    .linemask = 0xffff,
    .tcolor = 7,
    .r1 = 1,
    .c1 = 1,
    .r2 = 25,
    .c2 = 80,
    .row = 1,
    .col = 1,
    .wrap = _GWRAPON,
    .cursor = _GCURSORON,
    .fscale = 1,
    .gvx = 1,
};

static const long default_pal[16] = {
    _BLACK, _BLUE, _GREEN, _CYAN, _RED, _MAGENTA, _BROWN, _WHITE,
    _GRAY, _LIGHTBLUE, _LIGHTGREEN, _LIGHTCYAN, _LIGHTRED, _LIGHTMAGENTA, _YELLOW, _BRIGHTWHITE,
};

/* A pointer to the BIOS data area at OFF. */
static volatile uint8_t __far *
bda(unsigned off)
{
    return (volatile uint8_t __far *)GFAR(0x40, off);
}

/* Return nonzero in a graphics mode. */
static int
graphics(void)
{
    return __g.active;
}

/* Set the status, and return R. */
static short
status(short s, short r)
{
    M.status = s;
    return r;
}

/* ---- Modes. ---- */

/* The adapter that detectgraph finds, as a BGI driver. */
static int
adapter(void)
{
    static int a = -1;
    if (a < 0) {
        int d, m, saved = __g.result;
        detectgraph(&d, &m);
        __g.result = saved;
        a = d;
    }
    return a;
}

/* The BIOS mode of a graph.h mode, or 0 for none. */
static uint16_t
bios_of(short mode)
{
    switch (mode) {
    case _MRES4COLOR:
    case _MRESNOCOLOR:
        return 4;
    case _HRESBW:
        return 6;
    case _HERCMONO:
        return 0xffff;
    case _MRES16COLOR:
        return 0x0d;
    case _HRES16COLOR:
        return 0x0e;
    case _ERESCOLOR:
        return 0x10;
    case _VRES2COLOR:
        return 0x11;
    case _VRES16COLOR:
        return 0x12;
    case _MRES256COLOR:
        return 0x13;
    }
    return 0;
}

/* Return nonzero when the adapter can show graphics mode MODE. */
static int
mode_ok(short mode)
{
    int a = adapter();
    switch (mode) {
    case _MRES4COLOR:
    case _MRESNOCOLOR:
    case _HRESBW:
        return a == CGA || a == MCGA || a == EGA || a == EGA64 || a == VGA;
    case _HERCMONO:
        return a == HERCMONO;
    case _MRES16COLOR:
    case _HRES16COLOR:
    case _ERESCOLOR:
        return a == EGA || a == EGA64 || a == VGA;
    case _VRES2COLOR:
    case _MRES256COLOR:
        return a == VGA || a == MCGA;
    case _VRES16COLOR:
        return a == VGA;
    }
    return 0;
}

/* The mode for _MAXRESMODE and _MAXCOLORMODE. */
static short
best_mode(short which)
{
    switch (adapter()) {
    case VGA:
        return which == _MAXRESMODE ? _VRES16COLOR : _MRES256COLOR;
    case MCGA:
        return which == _MAXRESMODE ? _VRES2COLOR : _MRES256COLOR;
    case EGA:
    case EGA64:
        return _ERESCOLOR;
    case CGA:
        return which == _MAXRESMODE ? _HRESBW : _MRES4COLOR;
    case HERCMONO:
        return _HERCMONO;
    }
    return -1;
}

/* The text mode at the start of the program. */
static short start_mode = -1;

/* Set the state for a new mode: no origin, the whole screen, the default
 * colors and the text window. */
static void
reset_state(void)
{
    int text_cols = graphics() ? (__g.maxx + 1) / 8 : *bda(0x4a);
    int text_rows = graphics() ? M.rows : (*bda(0x84) ? *bda(0x84) + 1 : 25);
    M.ox = M.oy = 0;
    M.cl = M.ct = 0;
    M.cr = graphics() ? __g.maxx : 0;
    M.cb = graphics() ? __g.maxy : 0;
    M.color = graphics() ? (short)__g.maxcolor : 15;
    if (M.color > 15)
        M.color = 15;
    M.writemode = _GPSET;
    M.linemask = 0xffff;
    M.hasmask = 0;
    M.page = M.vpage = 0;
    M.tcolor = 7;
    M.tbk = 0;
    M.r1 = M.c1 = 1;
    M.r2 = (short)text_rows;
    M.c2 = (short)text_cols;
    M.row = M.col = 1;
    M.haswin = 0;
    M.hasarc = 0;
    M.gvx = 1;
    M.gvy = 0;
    for (int i = 0; i < 256; i++)
        M.pal[i] = i < 16 ? default_pal[i] : 0;
    if (graphics()) {
        setviewport(0, 0, __g.maxx, __g.maxy, CLIP_ON);
        setcolor(M.color);
    }
}

/* Set video mode MODE. Return the number of text rows, or 0. */
short
_setvideomode(short mode)
{
    return _setvideomoderows(mode, 0);
}

/* Set video mode MODE with ROWS text rows (0 for the default). Return the
 * number of text rows, or 0. */
short
_setvideomoderows(short mode, short rows)
{
    if (start_mode < 0)
        start_mode = (short)(*bda(0x49) & 0x7f);
    if (mode == _MAXRESMODE || mode == _MAXCOLORMODE)
        mode = best_mode(mode);
    if (mode == _DEFAULTMODE)
        mode = start_mode;
    if (mode < 0)
        return status(_GRMODENOTSUPPORTED, 0);
    if ((mode >= _TEXTBW40 && mode <= _TEXTC80) || mode == _TEXTMONO) {
        if (__g.active)
            closegraph();
        __g_int10((uint16_t)mode, 0, 0, 0);
        M.mode = mode;
        reset_state();
        if (rows && _settextrows(rows) == 0)
            return 0;
        return status(_GROK, M.r2);
    }
    uint16_t            b = bios_of(mode);
    const struct gmode *m = b ? __g_find_bios(b) : 0;
    if (!m || !mode_ok(mode) || !__g_enter(m))
        return status(_GRMODENOTSUPPORTED, 0);
    M.mode = mode;
    M.rows = (short)((__g.maxy + 1) / 8 > 30 ? 30 : (__g.maxy + 1) / 8);
    if (__g.maxy + 1 == 200)
        M.rows = 25;
    reset_state();
    if (rows && _settextrows(rows) == 0)
        return 0;
    return status(_GROK, M.rows);
}

/* Set the number of text rows. Return the rows set, or 0. */
short
_settextrows(short rows)
{
    if (graphics()) {
        int most = (__g.maxy + 1) / 8;
        if (rows == _MAXTEXTROWS)
            rows = (short)most;
        if (rows < 1 || rows > most)
            return status(_GRINVALIDPARAMETER, 0);
        M.rows = rows;
        M.r1 = M.c1 = M.row = M.col = 1;
        M.r2 = rows;
        return status(_GROK, rows);
    }
    /* In a text mode: 25 rows, or 43 or 50 with the 8 x 8 font. */
    int a = adapter();
    if (rows == _MAXTEXTROWS)
        rows = a == VGA ? 50 : a == EGA || a == EGA64 ? 43 : 25;
    if (rows == 25) {
        __g_int10((uint16_t)(M.mode < 0 ? 3 : M.mode), 0, 0, 0);
    } else if ((rows == 43 && (a == EGA || a == EGA64 || a == VGA)) || (rows == 50 && a == VGA)) {
        if (a == VGA)
            __g_int10(rows == 43 ? 0x1201 : 0x1202, 0x30, 0, 0); /* 350 or 400 lines */
        __g_int10((uint16_t)(M.mode < 0 ? 3 : M.mode), 0, 0, 0);
        __g_int10(0x1112, 0, 0, 0); /* the 8 x 8 font */
    } else {
        return status(_GRINVALIDPARAMETER, 0);
    }
    reset_state();
    return status(_GROK, M.r2);
}

/* Fill *VC with the configuration of the mode, and return VC. */
struct videoconfig __far *
_getvideoconfig(struct videoconfig __far *vc)
{
    int a = adapter();
    vc->mode = M.mode >= 0 ? M.mode : (short)(*bda(0x49) & 0x7f);
    if (graphics()) {
        vc->numxpixels = (short)(__g.maxx + 1);
        vc->numypixels = (short)(__g.maxy + 1);
        vc->numtextcols = (short)((__g.maxx + 1) / 8);
        vc->numtextrows = M.rows;
        vc->numcolors = (short)(__g.maxcolor + 1);
        vc->bitsperpixel = (short)(__g.m->layout == LAYOUT_PLANAR ? 4 : __g.m->bpp);
        vc->numvideopages = __g.m->pages;
    } else {
        vc->numxpixels = vc->numypixels = 0;
        vc->numtextcols = *bda(0x4a);
        vc->numtextrows = (short)(*bda(0x84) ? *bda(0x84) + 1 : 25);
        vc->numcolors = vc->mode == _TEXTMONO ? 2 : 32;
        vc->bitsperpixel = 0;
        vc->numvideopages = vc->mode == _TEXTMONO ? 1 : vc->numtextcols == 40 ? 8 : 4;
    }
    switch (a) {
    case VGA:
        vc->adapter = _VGA;
        vc->monitor = _ANALOGCOLOR;
        vc->memory = 256;
        break;
    case MCGA:
        vc->adapter = _MCGA;
        vc->monitor = _ANALOGCOLOR;
        vc->memory = 64;
        break;
    case EGA:
    case EGA64:
        vc->adapter = _EGA;
        vc->monitor = _ENHCOLOR;
        vc->memory = (short)(64 << ((*bda(0x87) >> 5) & 3));
        break;
    case CGA:
        vc->adapter = _CGA;
        vc->monitor = _COLOR;
        vc->memory = 16;
        break;
    case HERCMONO:
        vc->adapter = _HGC;
        vc->monitor = _MONO;
        vc->memory = 64;
        break;
    default:
        vc->adapter = _MDPA;
        vc->monitor = _MONO;
        vc->memory = 4;
        break;
    }
    return vc;
}

/* Draw on page PAGE. Return the old page, or -1. */
short
_setactivepage(short page)
{
    short old = M.page;
    int pages = graphics() ? __g.m->pages : (M.mode == _TEXTMONO ? 1 : 4);
    if (page < 0 || page >= pages)
        return status(_GRINVALIDPARAMETER, -1);
    if (graphics())
        setactivepage(page);
    M.page = page;
    return status(_GROK, old);
}

/* Show page PAGE. Return the old page, or -1. */
short
_setvisualpage(short page)
{
    short old = M.vpage;
    int pages = graphics() ? __g.m->pages : (M.mode == _TEXTMONO ? 1 : 4);
    if (page < 0 || page >= pages)
        return status(_GRINVALIDPARAMETER, -1);
    if (graphics())
        setvisualpage(page);
    else
        __g_int10((uint16_t)(0x0500 | page), 0, 0, 0);
    M.vpage = page;
    return status(_GROK, old);
}

/* Return the page that the functions draw on. */
short
_getactivepage(void)
{
    return M.page;
}

/* Return the page that the screen shows. */
short
_getvisualpage(void)
{
    return M.vpage;
}

/* Return the status of the last call. */
short
_grstatus(void)
{
    return M.status;
}

/* ---- Coordinates. ---- */

/* Make the BGI viewport the clip region. */
static void
sync_viewport(void)
{
    if (graphics())
        setviewport(M.cl, M.ct, M.cr, M.cb, CLIP_ON);
}

/* View x to BGI viewport x. */
static int
bx(int x)
{
    return x + M.ox - M.cl;
}

/* View y to BGI viewport y. */
static int
by(int y)
{
    return y + M.oy - M.ct;
}

/* Keep a physical rectangle on the screen, in order. */
static void
fix_rect(int *x1, int *y1, int *x2, int *y2)
{
    int t;
    if (*x1 > *x2) {
        t = *x1;
        *x1 = *x2;
        *x2 = t;
    }
    if (*y1 > *y2) {
        t = *y1;
        *y1 = *y2;
        *y2 = t;
    }
    if (*x1 < 0)
        *x1 = 0;
    if (*y1 < 0)
        *y1 = 0;
    if (*x2 > __g.maxx)
        *x2 = __g.maxx;
    if (*y2 > __g.maxy)
        *y2 = __g.maxy;
}

/* Clip to the physical rectangle (X1, Y1) to (X2, Y2). */
void
_setcliprgn(short x1, short y1, short x2, short y2)
{
    if (!graphics()) {
        status(_GRNOTINPROPERMODE, 0);
        return;
    }
    int l = x1, t = y1, r = x2, b = y2;
    fix_rect(&l, &t, &r, &b);
    if (l > r || t > b) {
        status(_GRINVALIDPARAMETER, 0);
        return;
    }
    M.cl = l;
    M.ct = t;
    M.cr = r;
    M.cb = b;
    sync_viewport();
    status(_GROK, 0);
}

/* Clip to the physical rectangle, and put the origin at its top left
 * corner. */
void
_setviewport(short x1, short y1, short x2, short y2)
{
    _setcliprgn(x1, y1, x2, y2);
    if (M.status == _GROK) {
        M.ox = M.cl;
        M.oy = M.ct;
    }
}

/* Put the origin at physical point (X, Y). Return the old origin. */
struct xycoord
_setvieworg(short x, short y)
{
    struct xycoord old = { (short)M.ox, (short)M.oy };
    M.ox = x;
    M.oy = y;
    return old;
}

/* Return the view coordinates of physical point (X, Y). */
struct xycoord
_getviewcoord(short x, short y)
{
    struct xycoord p = { (short)(x - M.ox), (short)(y - M.oy) };
    return p;
}

/* Return the physical coordinates of view point (X, Y). */
struct xycoord
_getphyscoord(short x, short y)
{
    struct xycoord p = { (short)(x + M.ox), (short)(y + M.oy) };
    return p;
}

/* Map a window onto the clip region. Return nonzero, or 0. */
short
_setwindow(short finvert, double wx1, double wy1, double wx2, double wy2)
{
    if (!graphics())
        return status(_GRNOTINPROPERMODE, 0);
    if (wx1 == wx2 || wy1 == wy2)
        return status(_GRINVALIDPARAMETER, 0);
    M.haswin = 1;
    M.winvert = finvert != 0;
    M.wx1 = wx1 < wx2 ? wx1 : wx2;
    M.wx2 = wx1 < wx2 ? wx2 : wx1;
    M.wy1 = wy1 < wy2 ? wy1 : wy2;
    M.wy2 = wy1 < wy2 ? wy2 : wy1;
    /* The window covers the clip region, and the origin is its corner. */
    M.ox = M.cl;
    M.oy = M.ct;
    return status(_GROK, 1);
}

/* Return the window coordinates of view point (X, Y). */
struct _wxycoord
_getwindowcoord(short x, short y)
{
    struct _wxycoord w = { (double)x, (double)y };
    if (!M.haswin)
        return w;
    double pw = M.cr - M.cl, ph = M.cb - M.ct;
    double fx = pw > 0 ? (x + M.ox - M.cl) / pw : 0, fy = ph > 0 ? (y + M.oy - M.ct) / ph : 0;
    w.wx = M.wx1 + fx * (M.wx2 - M.wx1);
    w.wy = M.winvert ? M.wy2 - fy * (M.wy2 - M.wy1) : M.wy1 + fy * (M.wy2 - M.wy1);
    return w;
}

/* ---- Colors. ---- */

/* Set the drawing color index. Return the old one, or -1. */
short
_setcolor(short color)
{
    short old = M.color;
    if (color < 0)
        return status(_GRINVALIDPARAMETER, -1);
    M.color = graphics() ? (short)(color & __g.maxcolor) : color;
    if (graphics())
        setcolor(M.color);
    return status(_GROK, old);
}

/* Return the drawing color index. */
short
_getcolor(void)
{
    return M.color;
}

/* The EGA color (rgbRGB) nearest to an 0x00BBGGRR color. */
static int
ega_color(long c)
{
    int out = 0;
    for (int i = 0; i < 3; i++) {
        int v = (int)((c >> (8 * i)) & 0x3f);
        int level = (v * 3 + 31) / 63; /* 0 to 3 */
        /* i is red, green, blue; the EGA bits are blue 0, green 1, red 2. */
        int bit = 2 - i;
        if (level & 2)
            out |= 1 << bit;
        if (level & 1)
            out |= 8 << bit;
    }
    return out;
}

/* The CGA color index (IRGB) nearest to an 0x00BBGGRR color. */
static int
cga_color(long c)
{
    int r = (int)(c & 0x3f), g = (int)((c >> 8) & 0x3f), b = (int)((c >> 16) & 0x3f);
    int out = (r >= 0x20 ? 4 : 0) | (g >= 0x20 ? 2 : 0) | (b >= 0x20 ? 1 : 0);
    if (r > 0x30 || g > 0x30 || b > 0x30 || (!out && (r | g | b) >= 0x10))
        out |= 8;
    return out;
}

/* Set color index INDEX to COLOR (0x00BBGGRR). Return the old color, or
 * -1. */
long
_remappalette(short index, long color)
{
    if (!graphics()) {
        M.status = _GRNOTINPROPERMODE;
        return -1;
    }
    if (index < 0 || index > __g.maxcolor) {
        M.status = _GRINVALIDPARAMETER;
        return -1;
    }
    long old = M.pal[index];
    const struct gmode *m = __g.m;
    int a = adapter();
    if ((a == VGA || a == MCGA) && m->bios != 0xffff && (m->colors >= 16 || m->bios == 0x11)) {
        /* The DAC register: the index itself with 256 colors, else the
         * palette register of the index. */
        int dac = index;
        if (m->colors == 16)
            dac = __g.pal.colors[index];
        else if (m->bios == 0x11)
            dac = index ? 0x3f : 0;
        uint8_t r = (uint8_t)(color & 0x3f), g = (uint8_t)((color >> 8) & 0x3f),
                b = (uint8_t)((color >> 16) & 0x3f);
        __g_int10(0x1010, (uint16_t)dac, (uint16_t)(g << 8 | b), (uint16_t)(r << 8));
    } else if (m->layout == LAYOUT_PLANAR) {
        setpalette(index, ega_color(color));
    } else if (index == 0 && m->colors == 4 && m->bios != 0xffff) {
        __g_int10(0x0b00, (uint16_t)(cga_color(color) | (*bda(0x66) & 0x10)), 0, 0);
    } else if (index == 0 && m->colors == 2 && m->bios == 6) {
        /* In mode 6 the CGA color register gives the color of the 1 bits. */
        __g_int10(0x0b00, (uint16_t)cga_color(color), 0, 0);
    } else {
        M.status = _GRINVALIDPARAMETER;
        return -1;
    }
    M.pal[index] = color;
    M.status = _GROK;
    return old;
}

/* Set all the color indexes of the mode from COLORS. Return nonzero, or 0. */
short
_remapallpalette(const long __far *colors)
{
    if (!graphics())
        return status(_GRNOTINPROPERMODE, 0);
    for (int i = 0; i <= __g.maxcolor; i++)
        if (_remappalette((short)i, colors[i]) == -1 && M.status < 0)
            return 0;
    return status(_GROK, 1);
}

/* Select CGA palette NUMBER (0 to 3). Return the old one, or -1. */
short
_selectpalette(short number)
{
    static short current;
    if (!graphics() || __g.m->colors != 4 || __g.m->bios == 0xffff)
        return status(_GRNOTINPROPERMODE, -1);
    if (number < 0 || number > 3)
        return status(_GRINVALIDPARAMETER, -1);
    short old = current;
    __g_int10(0x0b00, 0x0100 | (uint16_t)(number & 1), 0, 0);
    __g_int10(0x0b00, (uint16_t)((*bda(0x66) & 0x0f) | (number >= 2 ? 0x10 : 0)), 0, 0);
    current = number;
    return status(_GROK, old);
}

/* Set the background color. Return the old one. */
long
_setbkcolor(long color)
{
    if (graphics()) {
        long old = M.pal[0];
        _remappalette(0, color);
        return old;
    }
    long old = M.tbk;
    M.tbk = color & 7;
    return old;
}

/* Return the background color. */
long
_getbkcolor(void)
{
    return graphics() ? M.pal[0] : M.tbk;
}

/* ---- Drawing. ---- */

/* Set up the BGI for lines in the write mode, and return the color. */
static int
begin_lines(void)
{
    int c = M.color;
    switch (M.writemode) {
    case _GXOR:
        __g.op = OP_XOR;
        break;
    case _GOR:
        __g.op = OP_OR;
        break;
    case _GAND:
        __g.op = OP_AND;
        break;
    case _GPRESET:
        __g.op = OP_COPY;
        c = ~c & __g.maxcolor;
        break;
    default:
        __g.op = OP_COPY;
        break;
    }
    setlinestyle(USERBIT_LINE, M.linemask, NORM_WIDTH);
    return c;
}

/* A line in view coordinates, in the write mode. */
static void
draw_line(int x1, int y1, int x2, int y2)
{
    int saved = __g.color;
    __g.color = begin_lines();
    __g_line(bx(x1), by(y1), bx(x2), by(y2));
    __g.color = saved;
    __g.op = OP_COPY;
}

/* Set up the BGI fill for the fill mask and the color. */
static void
begin_fill(void)
{
    if (M.hasmask) {
        setfillpattern((const char *)M.mask, M.color);
        __g.filltransparent = 1;
    } else {
        setfillstyle(SOLID_FILL, M.color);
        __g.filltransparent = 0;
    }
    setlinestyle(SOLID_LINE, 0xffff, NORM_WIDTH);
    setcolor(M.color);
    setwritemode(COPY_PUT);
    __g.op = OP_COPY;
}

/* Return nonzero when the physical rectangle meets the clip region. */
static int
visible(int x1, int y1, int x2, int y2)
{
    int t;
    if (x1 > x2) {
        t = x1;
        x1 = x2;
        x2 = t;
    }
    if (y1 > y2) {
        t = y1;
        y1 = y2;
        y2 = t;
    }
    return x2 >= M.cl && x1 <= M.cr && y2 >= M.ct && y1 <= M.cb;
}

/* The status and result of a shape in the view rectangle. */
static short
drawn(int x1, int y1, int x2, int y2)
{
    if (!visible(x1 + M.ox, y1 + M.oy, x2 + M.ox, y2 + M.oy))
        return status(_GRNOOUTPUT, 0);
    return status(_GROK, 1);
}

/* Set pixel (X, Y) to the drawing color. Return its old color, or -1. */
short
_setpixel(short x, short y)
{
    if (!graphics())
        return status(_GRNOTINPROPERMODE, -1);
    int px = x + M.ox, py = y + M.oy;
    if (px < M.cl || px > M.cr || py < M.ct || py > M.cb)
        return status(_GRNOOUTPUT, -1);
    short old = (short)__g_get(px, py);
    __g.op = OP_COPY;
    __g_plot(px, py, M.color);
    return status(_GROK, old);
}

/* Return the color of pixel (X, Y), or -1. */
short
_getpixel(short x, short y)
{
    if (!graphics())
        return status(_GRNOTINPROPERMODE, -1);
    int px = x + M.ox, py = y + M.oy;
    if (px < 0 || px > __g.maxx || py < 0 || py > __g.maxy)
        return status(_GRNOOUTPUT, -1);
    return status(_GROK, (short)__g_get(px, py));
}

static struct xycoord cp;

/* Move the current position to (X, Y). Return the old position. */
struct xycoord
_moveto(short x, short y)
{
    struct xycoord old = cp;
    cp.xcoord = x;
    cp.ycoord = y;
    return old;
}

/* Return the current position. */
struct xycoord
_getcurrentposition(void)
{
    return cp;
}

/* Draw a line from the current position to (X, Y), and move there. */
short
_lineto(short x, short y)
{
    if (!graphics())
        return status(_GRNOTINPROPERMODE, 0);
    short r = drawn(cp.xcoord, cp.ycoord, x, y);
    draw_line(cp.xcoord, cp.ycoord, x, y);
    cp.xcoord = x;
    cp.ycoord = y;
    return r;
}

/* Draw the border of a rectangle, or fill it. */
short
_rectangle(short control, short x1, short y1, short x2, short y2)
{
    if (!graphics())
        return status(_GRNOTINPROPERMODE, 0);
    if (control != _GBORDER && control != _GFILLINTERIOR)
        return status(_GRINVALIDPARAMETER, 0);
    short r = drawn(x1, y1, x2, y2);
    if (control == _GFILLINTERIOR) {
        begin_fill();
        bar(bx(x1), by(y1), bx(x2), by(y2));
    } else {
        draw_line(x1, y1, x2, y1);
        draw_line(x2, y1, x2, y2);
        draw_line(x2, y2, x1, y2);
        draw_line(x1, y2, x1, y1);
    }
    return r;
}

/* The center and radii of a bounding rectangle, in BGI coordinates. */
static void
ellipse_of(int x1, int y1, int x2, int y2, int *cx, int *cy, int *rx, int *ry)
{
    *cx = bx((x1 + x2) / 2);
    *cy = by((y1 + y2) / 2);
    *rx = (x2 > x1 ? x2 - x1 : x1 - x2) / 2;
    *ry = (y2 > y1 ? y2 - y1 : y1 - y2) / 2;
}

/* Draw the border of the ellipse in a rectangle, or fill it. */
short
_ellipse(short control, short x1, short y1, short x2, short y2)
{
    if (!graphics())
        return status(_GRNOTINPROPERMODE, 0);
    if (control != _GBORDER && control != _GFILLINTERIOR)
        return status(_GRINVALIDPARAMETER, 0);
    short r = drawn(x1, y1, x2, y2);
    int cx, cy, rx, ry;
    ellipse_of(x1, y1, x2, y2, &cx, &cy, &rx, &ry);
    begin_fill();
    if (M.writemode == _GXOR)
        setwritemode(XOR_PUT);
    if (control == _GFILLINTERIOR)
        fillellipse(cx, cy, rx, ry);
    else
        ellipse(cx, cy, 0, 360, rx, ry);
    setwritemode(COPY_PUT);
    return r;
}

/* The angle in degrees (counterclockwise, 0 to the right) of the ray from
 * the center of the rectangle to (x, y), on the ellipse. */
static int
angle_of(int x1, int y1, int x2, int y2, int x, int y)
{
    double cx = (x1 + x2) / 2.0, cy = (y1 + y2) / 2.0;
    double rx = abs(x2 - x1) / 2.0, ry = abs(y2 - y1) / 2.0;
    double dx = x - cx, dy = cy - y;
    if (rx < 1)
        rx = 1;
    if (ry < 1)
        ry = 1;
    double a = atan2(dy / ry, dx / rx) * 180.0 / M_PI;
    int d = (int)floor(a + 0.5);
    return d < 0 ? d + 360 : d;
}

/* Draw an arc or a pie, and keep its ends for _getarcinfo. */
static short
arc_or_pie(int pie, short control, short x1, short y1, short x2, short y2, short x3, short y3,
           short x4, short y4)
{
    if (!graphics())
        return status(_GRNOTINPROPERMODE, 0);
    short r = drawn(x1, y1, x2, y2);
    int cx, cy, rx, ry;
    ellipse_of(x1, y1, x2, y2, &cx, &cy, &rx, &ry);
    int st = angle_of(x1, y1, x2, y2, x3, y3), end = angle_of(x1, y1, x2, y2, x4, y4);
    if (end <= st)
        end += 360;
    begin_fill();
    if (pie && control == _GFILLINTERIOR) {
        sector(cx, cy, st, end, rx, ry);
    } else {
        ellipse(cx, cy, st, end, rx, ry);
        if (pie) {
            struct arccoordstype ac;
            getarccoords(&ac);
            line(cx, cy, ac.xstart, ac.ystart);
            line(cx, cy, ac.xend, ac.yend);
        }
    }
    struct arccoordstype ac;
    getarccoords(&ac);
    /* Back to view coordinates. */
    int dx = M.cl - M.ox, dy = M.ct - M.oy;
    M.arcs.xcoord = (short)(ac.xstart + dx);
    M.arcs.ycoord = (short)(ac.ystart + dy);
    M.arce.xcoord = (short)(ac.xend + dx);
    M.arce.ycoord = (short)(ac.yend + dy);
    int mid = (st + end) / 2;
    M.arcf.xcoord = (short)(cx + dx + rx * (long)__g_cos(mid) / 16384);
    M.arcf.ycoord = (short)(cy + dy - ry * (long)__g_sin(mid) / 16384);
    M.hasarc = 1;
    return r;
}

/* Draw an arc of the ellipse in the rectangle (X1, Y1) to (X2, Y2). */
short
_arc(short x1, short y1, short x2, short y2, short x3, short y3, short x4, short y4)
{
    return arc_or_pie(0, _GBORDER, x1, y1, x2, y2, x3, y3, x4, y4);
}

/* Draw the border of a pie of an ellipse, or fill it. */
short
_pie(short control, short x1, short y1, short x2, short y2, short x3, short y3, short x4,
     short y4)
{
    if (control != _GBORDER && control != _GFILLINTERIOR)
        return status(_GRINVALIDPARAMETER, 0);
    return arc_or_pie(1, control, x1, y1, x2, y2, x3, y3, x4, y4);
}

/* Give the ends of the last arc or pie, and a point in the pie. */
short
_getarcinfo(struct xycoord __far *start, struct xycoord __far *end,
            struct xycoord __far *fillpoint)
{
    if (!M.hasarc)
        return status(_GRERROR, 0);
    *start = M.arcs;
    *end = M.arce;
    *fillpoint = M.arcf;
    return status(_GROK, 1);
}

/* Draw the border of a polygon of N points, or fill it. */
short
_polygon(short control, const struct xycoord __far *points, short n)
{
    if (!graphics())
        return status(_GRNOTINPROPERMODE, 0);
    if (n < 2 || (control != _GBORDER && control != _GFILLINTERIOR))
        return status(_GRINVALIDPARAMETER, 0);
    int minx = points[0].xcoord, maxx = minx, miny = points[0].ycoord, maxy = miny;
    for (int i = 1; i < n; i++) {
        if (points[i].xcoord < minx)
            minx = points[i].xcoord;
        if (points[i].xcoord > maxx)
            maxx = points[i].xcoord;
        if (points[i].ycoord < miny)
            miny = points[i].ycoord;
        if (points[i].ycoord > maxy)
            maxy = points[i].ycoord;
    }
    short r = drawn(minx, miny, maxx, maxy);
    if (control == _GBORDER) {
        for (int i = 0; i < n; i++) {
            int j = i + 1 == n ? 0 : i + 1;
            draw_line(points[i].xcoord, points[i].ycoord, points[j].xcoord, points[j].ycoord);
        }
        return r;
    }
    /* fillpoly takes the points as pairs of ints, in up to 64 points at a
     * time; more do not fit on the stack of a small program. */
    int pts[2 * 65];
    if (n > 64)
        return status(_GRINSUFFICIENTMEMORY, 0);
    for (int i = 0; i < n; i++) {
        pts[2 * i] = bx(points[i].xcoord);
        pts[2 * i + 1] = by(points[i].ycoord);
    }
    begin_fill();
    fillpoly(n, pts);
    return r;
}

/* Fill from (X, Y) up to the pixels of color BOUNDARY. */
short
_floodfill(short x, short y, short boundary)
{
    if (!graphics())
        return status(_GRNOTINPROPERMODE, 0);
    int px = x + M.ox, py = y + M.oy;
    if (px < M.cl || px > M.cr || py < M.ct || py > M.cb)
        return status(_GRNOOUTPUT, 0);
    if ((int)__g_get(px, py) == (boundary & __g.maxcolor))
        return status(_GRNOOUTPUT, 0);
    begin_fill();
    floodfill(bx(x), by(y), boundary & __g.maxcolor);
    return status(_GROK, 1);
}

/* Clear the screen, the clip region or the text window. */
void
_clearscreen(short area)
{
    if (!graphics()) {
        uint8_t attr = (uint8_t)((M.tbk & 7) << 4 | (M.tcolor & 15));
        int r1 = 0, c1 = 0, r2 = (*bda(0x84) ? *bda(0x84) : 24), c2 = *bda(0x4a) - 1;
        if (area == _GWINDOW) {
            r1 = M.r1 - 1;
            c1 = M.c1 - 1;
            r2 = M.r2 - 1;
            c2 = M.c2 - 1;
        }
        __g_int10(0x0600, (uint16_t)(attr << 8), (uint16_t)(r1 << 8 | c1),
                  (uint16_t)(r2 << 8 | c2));
        M.row = M.col = 1;
        return;
    }
    int l = 0, t = 0, r = __g.maxx, b = __g.maxy;
    if (area == _GVIEWPORT) {
        l = M.cl;
        t = M.ct;
        r = M.cr;
        b = M.cb;
    } else if (area == _GWINDOW) {
        int ch = (__g.maxy + 1) / M.rows;
        l = (M.c1 - 1) * 8;
        t = (M.r1 - 1) * ch;
        r = M.c2 * 8 - 1;
        b = M.r2 * ch - 1;
        M.row = M.col = 1;
    }
    fix_rect(&l, &t, &r, &b);
    __g.op = OP_COPY;
    for (int y = t; y <= b; y++)
        __g_hline(l, r, y, 0);
}

/* Set the fill mask, or fill solid with a null MASK. */
void
_setfillmask(const unsigned char __far *mask)
{
    if (!mask) {
        M.hasmask = 0;
        return;
    }
    for (int i = 0; i < 8; i++)
        M.mask[i] = mask[i];
    M.hasmask = 1;
}

/* Copy the fill mask to MASK and return MASK, or return null when the fill
 * is solid. */
unsigned char __far *
_getfillmask(unsigned char __far *mask)
{
    if (!M.hasmask)
        return 0;
    for (int i = 0; i < 8; i++)
        mask[i] = M.mask[i];
    return mask;
}

/* Set the line style mask. */
void
_setlinestyle(unsigned short mask)
{
    M.linemask = mask;
}

/* Return the line style mask. */
unsigned short
_getlinestyle(void)
{
    return M.linemask;
}

/* Set the write mode of lines. Return the old one, or -1. */
short
_setwritemode(short action)
{
    if (action < _GOR || action > _GXOR)
        return status(_GRINVALIDPARAMETER, -1);
    short old = M.writemode;
    M.writemode = action;
    return status(_GROK, old);
}

/* Return the write mode of lines. */
short
_getwritemode(void)
{
    return M.writemode;
}

/* ---- Images: two 16-bit words (width and height), then the rows of
 * pixels, packed into whole bytes, as in <graphics.h>. ---- */

/* Bits for each pixel in an image. */
static unsigned
image_bpp(void)
{
    return __g.m->layout == LAYOUT_PLANAR ? 4 : __g.m->bpp;
}

/* Return the bytes that an image of the rectangle needs. */
long
_imagesize(short x1, short y1, short x2, short y2)
{
    if (!graphics()) {
        M.status = _GRNOTINPROPERMODE;
        return 0;
    }
    long w = (x2 > x1 ? x2 - x1 : x1 - x2) + 1, h = (y2 > y1 ? y2 - y1 : y1 - y2) + 1;
    M.status = _GROK;
    return 4 + (w * (long)image_bpp() + 7) / 8 * h;
}

/* Copy the rectangle (X1, Y1) to (X2, Y2) to IMAGE. */
void
_getimage(short x1, short y1, short x2, short y2, char __huge *image)
{
    if (!graphics()) {
        status(_GRNOTINPROPERMODE, 0);
        return;
    }
    int l = (x1 < x2 ? x1 : x2) + M.ox, t = (y1 < y2 ? y1 : y2) + M.oy;
    unsigned w = (unsigned)(x2 > x1 ? x2 - x1 : x1 - x2) + 1;
    unsigned h = (unsigned)(y2 > y1 ? y2 - y1 : y1 - y2) + 1, bpp = image_bpp();
    unsigned long rowbytes = ((unsigned long)w * bpp + 7) / 8;
    unsigned char __huge *p = (unsigned char __huge *)image;
    p[0] = (unsigned char)w;
    p[1] = (unsigned char)(w >> 8);
    p[2] = (unsigned char)h;
    p[3] = (unsigned char)(h >> 8);
    p += 4;
    for (unsigned y = 0; y < h; y++, p += rowbytes) {
        for (unsigned long i = 0; i < rowbytes; i++)
            p[i] = 0;
        int sy = t + (int)y;
        if (sy < 0 || sy > __g.maxy)
            continue;
        for (unsigned x = 0; x < w; x++) {
            int sx = l + (int)x;
            if (sx < 0 || sx > __g.maxx)
                continue;
            unsigned c = __g_get(sx, sy);
            unsigned long bit = (unsigned long)x * bpp;
            p[bit >> 3] |= (unsigned char)(c << (8 - bpp - (bit & 7)));
        }
    }
    status(_GROK, 0);
}

/* Put IMAGE at (X, Y) with ACTION. */
void
_putimage(short x, short y, char __huge *image, short action)
{
    if (!graphics()) {
        status(_GRNOTINPROPERMODE, 0);
        return;
    }
    const unsigned char __huge *p = (const unsigned char __huge *)image;
    unsigned w = p[0] | p[1] << 8, h = p[2] | p[3] << 8, bpp = image_bpp();
    unsigned long rowbytes = ((unsigned long)w * bpp + 7) / 8;
    unsigned mask = (1u << bpp) - 1;
    p += 4;
    switch (action) {
    case _GXOR:
        __g.op = OP_XOR;
        break;
    case _GOR:
        __g.op = OP_OR;
        break;
    case _GAND:
        __g.op = OP_AND;
        break;
    default:
        __g.op = OP_COPY;
        break;
    }
    int l = x + M.ox, t = y + M.oy;
    for (unsigned yy = 0; yy < h; yy++, p += rowbytes) {
        int sy = t + (int)yy;
        if (sy < M.ct || sy > M.cb)
            continue;
        for (unsigned xx = 0; xx < w; xx++) {
            int sx = l + (int)xx;
            if (sx < M.cl || sx > M.cr)
                continue;
            unsigned long bit = (unsigned long)xx * bpp;
            unsigned c = (p[bit >> 3] >> (8 - bpp - (bit & 7))) & mask;
            if (action == _GPRESET)
                c = ~c & mask;
            __g_plot(sx, sy, (int)c);
        }
    }
    __g.op = OP_COPY;
    status(_GROK, 0);
}

/* ---- Text at rows and columns. ---- */

/* The height of a text cell in a graphics mode. */
static int
cell_height(void)
{
    return (__g.maxy + 1) / M.rows;
}

/* The glyph of character C in the 8 x 8 font of the BIOS, or null. */
static const uint8_t __far *
glyph(unsigned char c)
{
    if (c < 128)
        return __g.font_lo ? __g.font_lo + c * 8 : 0;
    return __g.font_hi ? __g.font_hi + (c - 128) * 8 : 0;
}

/* Put character C at screen row R and column C (from 0). */
static void
put_cell(int r, int col, unsigned char c)
{
    if (graphics()) {
        int ch = cell_height(), top = r * ch, pad = (ch - 8) / 2;
        int fg = M.tcolor & __g.maxcolor;
        const uint8_t __far *g = glyph(c);
        __g.op = OP_COPY;
        for (int y = 0; y < ch; y++) {
            int     gy = y - pad;
            uint8_t bits = g && gy >= 0 && gy < 8 ? g[gy] : 0;
            for (int x = 0; x < 8; x++)
                __g_plot(col * 8 + x, top + y, (bits & (0x80 >> x)) ? fg : 0);
        }
        return;
    }
    int      cols = *bda(0x4a);
    uint16_t seg = (*bda(0x49) & 0x7f) == 7 ? 0xb000 : 0xb800;
    uint16_t pageoff = (uint16_t)(M.page * *(volatile uint16_t __far *)GFAR(0x40, 0x4c));
    uint8_t  attr = (uint8_t)((M.tbk & 7) << 4 | (M.tcolor & 15) | (M.tcolor & 16 ? 0x80 : 0));
    volatile uint8_t __far *v = (volatile uint8_t __far *)GFAR(seg, pageoff + (r * cols + col) * 2);
    v[0] = c;
    v[1] = attr;
}

/* Move the BIOS cursor to the text position. */
static void
place_cursor(void)
{
    if (!graphics())
        __g_int10(0x0200, (uint16_t)(M.page << 8),
                  0, (uint16_t)((M.r1 + M.row - 2) << 8 | (M.c1 + M.col - 2)));
}

/* Scroll the text window up (LINES more than 0) or down. */
void
_scrolltextwindow(short lines)
{
    int n = lines < 0 ? -lines : lines, h = M.r2 - M.r1 + 1;
    if (n == 0)
        return;
    if (n > h)
        n = h;
    if (!graphics()) {
        uint8_t attr = (uint8_t)((M.tbk & 7) << 4 | (M.tcolor & 15));
        __g_int10((uint16_t)((lines > 0 ? 0x0600 : 0x0700) | n), (uint16_t)(attr << 8),
                  (uint16_t)((M.r1 - 1) << 8 | (M.c1 - 1)),
                  (uint16_t)((M.r2 - 1) << 8 | (M.c2 - 1)));
        return;
    }
    int ch = cell_height(), l = (M.c1 - 1) * 8, r = M.c2 * 8 - 1;
    int t = (M.r1 - 1) * ch, b = M.r2 * ch - 1, d = n * ch;
    if (r > __g.maxx)
        r = __g.maxx;
    if (b > __g.maxy)
        b = __g.maxy;
    __g.op = OP_COPY;
    if (lines > 0) {
        for (int y = t; y <= b; y++)
            for (int x = l; x <= r; x++)
                __g_plot(x, y, y + d <= b ? (int)__g_get(x, y + d) : 0);
    } else {
        for (int y = b; y >= t; y--)
            for (int x = l; x <= r; x++)
                __g_plot(x, y, y - d >= t ? (int)__g_get(x, y - d) : 0);
    }
}

/* Write N characters at S. With CONTROL, a newline starts a new line. */
static void
write_text(const char __far *s, int n, int control)
{
    int w = M.c2 - M.c1 + 1, h = M.r2 - M.r1 + 1;
    for (int i = 0; i < n; i++) {
        unsigned char c = (unsigned char)s[i];
        if (control && c == '\n') {
            M.col = 1;
            if (++M.row > h) {
                _scrolltextwindow(1);
                M.row = (short)h;
            }
            continue;
        }
        if (M.col > w) {
            if (!M.wrap)
                continue;
            M.col = 1;
            if (++M.row > h) {
                _scrolltextwindow(1);
                M.row = (short)h;
            }
        }
        put_cell(M.r1 + M.row - 2, M.c1 + M.col - 2, c);
        M.col++;
    }
    place_cursor();
}

/* Write TEXT at the text position. A newline starts a new line. */
void
_outtext(const char __far *text)
{
    write_text(text, (int)_fstrlen(text), 1);
}

/* Write LENGTH characters of TEXT. Control characters show as characters. */
void
_outmem(const char __far *text, short length)
{
    write_text(text, length, 0);
}

/* Set the text color. Return the old one. */
short
_settextcolor(short color)
{
    short old = M.tcolor;
    M.tcolor = color;
    return old;
}

/* Return the text color. */
short
_gettextcolor(void)
{
    return M.tcolor;
}

/* Set the cursor shape. Return the old one. */
short
_settextcursor(short attr)
{
    short old = _gettextcursor();
    if (!graphics())
        __g_int10(0x0100, 0, (uint16_t)attr, 0);
    return old;
}

/* Return the cursor shape. */
short
_gettextcursor(void)
{
    return (short)*(volatile uint16_t __far *)GFAR(0x40, 0x60);
}

/* Show or hide the cursor. Return the old setting. */
short
_displaycursor(short toggle)
{
    short old = M.cursor;
    static uint16_t shape;
    if (!graphics()) {
        if (toggle == _GCURSOROFF && M.cursor == _GCURSORON) {
            shape = (uint16_t)_gettextcursor();
            __g_int10(0x0100, 0, 0x2000, 0);
        } else if (toggle == _GCURSORON && M.cursor == _GCURSOROFF) {
            __g_int10(0x0100, 0, shape ? shape : 0x0607, 0);
        }
    }
    M.cursor = toggle ? _GCURSORON : _GCURSOROFF;
    return old;
}

/* Move the text position to ROW and COL in the window. Return the old
 * position. */
struct rccoord
_settextposition(short row, short col)
{
    struct rccoord old = { M.row, M.col };
    int            w = M.c2 - M.c1 + 1, h = M.r2 - M.r1 + 1;
    M.row = row < 1 ? 1 : row > h ? (short)h : row;
    M.col = col < 1 ? 1 : col > w ? (short)w : col;
    place_cursor();
    return old;
}

/* Return the text position. */
struct rccoord
_gettextposition(void)
{
    struct rccoord p = { M.row, M.col };
    return p;
}

/* Set the text window, and move the text position to its top left. */
void
_settextwindow(short r1, short c1, short r2, short c2)
{
    int rows = graphics() ? M.rows : (*bda(0x84) ? *bda(0x84) + 1 : 25);
    int cols = graphics() ? (__g.maxx + 1) / 8 : *bda(0x4a);
    if (r1 > r2) {
        short t = r1;
        r1 = r2;
        r2 = t;
    }
    if (c1 > c2) {
        short t = c1;
        c1 = c2;
        c2 = t;
    }
    M.r1 = r1 < 1 ? 1 : r1;
    M.c1 = c1 < 1 ? 1 : c1;
    M.r2 = r2 > rows ? (short)rows : r2;
    M.c2 = c2 > cols ? (short)cols : c2;
    M.row = M.col = 1;
    place_cursor();
}

/* Give the corners of the text window. */
void
_gettextwindow(short __far *r1, short __far *c1, short __far *r2, short __far *c2)
{
    *r1 = M.r1;
    *c1 = M.c1;
    *r2 = M.r2;
    *c2 = M.c2;
}

/* Wrap or cut text at the edge of the window. Return the old setting. */
short
_wrapon(short option)
{
    short old = M.wrap;
    M.wrap = option ? _GWRAPON : _GWRAPOFF;
    return old;
}

/* ---- Font text. ---- */

/* Register the font of the library. Return the number of fonts (1). */
short
_registerfonts(const char __far *pathname)
{
    (void)pathname;
    M.fonts = 1;
    return status(_GROK, 1);
}

/* Remove the registered fonts. */
void
_unregisterfonts(void)
{
    M.fonts = 0;
}

/* Read a decimal number at *S and move *S past it. */
static int
number(const char __far **s)
{
    int n = 0;
    while (**s >= '0' && **s <= '9')
        n = n * 10 + (*(*s)++ - '0');
    return n;
}

/* Select the font size from the h and w options. Return 0, or -1. */
short
_setfont(const char __far *options)
{
    if (!M.fonts)
        return status(_GRERROR, -1);
    int h = 8, w = 8;
    for (const char __far *s = options; *s;) {
        char c = *s++;
        if (c == 'h' || c == 'H')
            h = number(&s);
        else if (c == 'w' || c == 'W')
            w = number(&s);
        else if (c == '\'') {
            while (*s && *s != '\'')
                s++;
            if (*s)
                s++;
        }
    }
    int size = h > w ? h : w;
    int scale = (size + 4) / 8;
    if (scale < 1)
        scale = 1;
    if (scale > 10)
        scale = 10;
    M.fscale = (short)scale;
    return status(_GROK, 0);
}

/* Fill *INFO with the font. Return 0, or -1. */
short
_getfontinfo(struct _fontinfo __far *info)
{
    if (!M.fonts)
        return status(_GRERROR, -1);
    int s = M.fscale * 8;
    info->type = 0;
    info->ascent = s;
    info->pixwidth = s;
    info->pixheight = s;
    info->avgwidth = s;
    info->filename[0] = '\0';
    _fmemcpy(info->facename, "BIOS 8x8", 9);
    return status(_GROK, 0);
}

/* Return the width of TEXT in pixels in the font. */
short
_getgtextextent(const char __far *text)
{
    if (!M.fonts)
        return status(_GRERROR, -1);
    return (short)(_fstrlen(text) * 8 * M.fscale);
}

/* Draw TEXT in the font at the current position, and move past it. */
void
_outgtext(const char __far *text)
{
    if (!graphics() || !M.fonts) {
        status(_GRNOTINPROPERMODE, 0);
        return;
    }
    char   buf[81];
    size_t n = _fstrlen(text);
    while (n) {
        size_t k = n < sizeof(buf) - 1 ? n : sizeof(buf) - 1;
        _fmemcpy(buf, text, k);
        buf[k] = '\0';
        settextstyle(DEFAULT_FONT, M.gvy ? VERT_DIR : HORIZ_DIR, M.fscale);
        settextjustify(LEFT_TEXT, M.gvy ? BOTTOM_TEXT : TOP_TEXT);
        setcolor(M.color);
        __g.op = OP_COPY;
        outtextxy(bx(cp.xcoord), by(cp.ycoord), buf);
        int len = (int)k * 8 * M.fscale;
        if (M.gvy)
            cp.ycoord = (short)(cp.ycoord - len);
        else
            cp.xcoord = (short)(cp.xcoord + len);
        text += k;
        n -= k;
    }
    status(_GROK, 0);
}

/* Set the direction of font text. Return the old one. */
struct xycoord
_setgtextvector(short x, short y)
{
    struct xycoord old = { M.gvx, M.gvy };
    if (y > 0) {
        M.gvx = 0;
        M.gvy = 1;
    } else if (x > 0) {
        M.gvx = 1;
        M.gvy = 0;
    } else {
        status(_GRPARAMETERALTERED, 0);
    }
    return old;
}
