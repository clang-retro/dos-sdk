/* <graph.h>: the graphics and text functions of Microsoft C 6.0, on the
 * drivers of <graphics.h>. Link with -lgraph.
 *
 * Copyright (c) 2026 clang-retro contributors
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#ifndef _GRAPH_H_
#define _GRAPH_H_

#ifdef __cplusplus
extern "C" {
#endif

/* The video configuration that _getvideoconfig gives. */
struct videoconfig {
    short numxpixels;    /* pixels across, 0 in a text mode */
    short numypixels;    /* pixels down, 0 in a text mode */
    short numtextcols;   /* text columns */
    short numtextrows;   /* text rows */
    short numcolors;     /* colors */
    short bitsperpixel;  /* bits for each pixel, 0 in a text mode */
    short numvideopages; /* video pages */
    short mode;          /* the mode (_TEXTC80 and the others) */
    short adapter;       /* the adapter (_VGA and the others) */
    short monitor;       /* the monitor (_ANALOGCOLOR and the others) */
    short memory;        /* video memory in KiB */
};

/* A point, and a text position (row and column, from 1). */
struct xycoord {
    short xcoord;
    short ycoord;
};
struct rccoord {
    short row;
    short col;
};
/* A point in window coordinates. */
struct _wxycoord {
    double wx;
    double wy;
};

/* A font, as _getfontinfo gives it. */
struct _fontinfo {
    int  type;      /* 0: bitmap */
    int  ascent;    /* pixels from the top to the base line */
    int  pixwidth;  /* the width of a character, 0 for a proportional font */
    int  pixheight; /* the height of a character */
    int  avgwidth;  /* the mean width of a character */
    char filename[81];
    char facename[32];
};

/* The modes of _setvideomode. */
#define _MAXRESMODE    (-3) /* the graphics mode with the most pixels */
#define _MAXCOLORMODE  (-2) /* the graphics mode with the most colors */
#define _DEFAULTMODE   (-1) /* the mode at the start of the program */
#define _TEXTBW40      0
#define _TEXTC40       1
#define _TEXTBW80      2
#define _TEXTC80       3
#define _MRES4COLOR    4  /* 320 x 200, 4 colors */
#define _MRESNOCOLOR   5  /* 320 x 200, 4 grays */
#define _HRESBW        6  /* 640 x 200, 2 colors */
#define _TEXTMONO      7
#define _HERCMONO      8  /* 720 x 348, Hercules */
#define _MRES16COLOR   13 /* 320 x 200, 16 colors */
#define _HRES16COLOR   14 /* 640 x 200, 16 colors */
#define _ERESNOCOLOR   15 /* 640 x 350, monochrome EGA */
#define _ERESCOLOR     16 /* 640 x 350, 16 colors */
#define _VRES2COLOR    17 /* 640 x 480, 2 colors */
#define _VRES16COLOR   18 /* 640 x 480, 16 colors */
#define _MRES256COLOR  19 /* 320 x 200, 256 colors */
#define _ORESCOLOR     64 /* 640 x 400, Olivetti */

/* The adapters and monitors of struct videoconfig. */
#define _MDPA        0x0001
#define _CGA         0x0002
#define _EGA         0x0004
#define _MCGA        0x0008
#define _VGA         0x0010
#define _HGC         0x0020
#define _OCGA        0x0042
#define _OEGA        0x0044
#define _OVGA        0x0058
#define _MONO        0x0001
#define _COLOR       0x0002
#define _ENHCOLOR    0x0004
#define _ANALOGMONO  0x0008
#define _ANALOGCOLOR 0x0010
#define _ANALOG      0x0018

/* The results of _grstatus. Errors are below 0, warnings above. */
#define _GROK                   0
#define _GRERROR                (-1)
#define _GRMODENOTSUPPORTED     (-2)
#define _GRNOTINPROPERMODE      (-3)
#define _GRINVALIDPARAMETER     (-4)
#define _GRFONTFILENOTFOUND     (-5)
#define _GRINVALIDFONTFILE      (-6)
#define _GRCORRUPTEDFONTFILE    (-7)
#define _GRINSUFFICIENTMEMORY   (-8)
#define _GRINVALIDIMAGEBUFFER   (-9)
#define _GRNOOUTPUT             1
#define _GRCLIPPED              2
#define _GRPARAMETERALTERED     3

/* The control argument of the shapes, and the area of _clearscreen. */
#define _GBORDER        2
#define _GFILLINTERIOR  3
#define _GCLEARSCREEN   0
#define _GVIEWPORT      1
#define _GWINDOW        2

/* The cursor, text wrap and scroll arguments. */
#define _GCURSOROFF     0
#define _GCURSORON      1
#define _GWRAPOFF       0
#define _GWRAPON        1
#define _GSCROLLUP      1
#define _GSCROLLDOWN    (-1)
#define _MAXTEXTROWS    (-1)

/* The actions of _putimage and the write modes of _setwritemode. */
#define _GOR    0
#define _GAND   1
#define _GPRESET 2
#define _GPSET  3
#define _GXOR   4

/* The colors of _remappalette and _setbkcolor in a graphics mode:
 * 0x00BBGGRR, with 6 bits for each part. */
#define _BLACK        0x000000L
#define _BLUE         0x2a0000L
#define _GREEN        0x002a00L
#define _CYAN         0x2a2a00L
#define _RED          0x00002aL
#define _MAGENTA      0x2a002aL
#define _BROWN        0x00152aL
#define _WHITE        0x2a2a2aL
#define _GRAY         0x151515L
#define _LIGHTBLUE    0x3f1515L
#define _LIGHTGREEN   0x153f15L
#define _LIGHTCYAN    0x3f3f15L
#define _LIGHTRED     0x15153fL
#define _LIGHTMAGENTA 0x3f153fL
#define _YELLOW       0x153f3fL
#define _BRIGHTWHITE  0x3f3f3fL

/* Modes and configuration. */

/* Set a video mode. Return the number of text rows, or 0. */
short _setvideomode(short __mode);
/* Set a video mode with __rows text rows (_MAXTEXTROWS for the most).
 * Return the number of text rows, or 0. */
short _setvideomoderows(short __mode, short __rows);
/* Fill *__config with the configuration of the mode, and return it. */
struct videoconfig __far *_getvideoconfig(struct videoconfig __far *__config);
/* Set the number of text rows. Return the rows set, or 0. */
short _settextrows(short __rows);
/* The page to draw on, and the page to show. They return the old page,
 * or -1. */
short _setactivepage(short __page);
short _setvisualpage(short __page);
short _getactivepage(void);
short _getvisualpage(void);
/* The status of the last call. */
short _grstatus(void);

/* Coordinates. Physical coordinates have their origin at the top left
 * of the screen. View coordinates have their origin where _setvieworg or
 * _setviewport put it. */

/* Clip to the rectangle, and put the origin at its top left corner. */
void              _setviewport(short __x1, short __y1, short __x2, short __y2);
/* Clip to the rectangle, in physical coordinates. */
void              _setcliprgn(short __x1, short __y1, short __x2, short __y2);
/* Put the origin at the physical point. Return the old origin. */
struct xycoord    _setvieworg(short __x, short __y);
/* Convert physical to view coordinates, and back. */
struct xycoord    _getviewcoord(short __x, short __y);
struct xycoord    _getphyscoord(short __x, short __y);
/* Map the window (__wx1, __wy1) to (__wx2, __wy2) onto the clip region.
 * With __finvert, y goes up. Return nonzero, or 0 when the window is
 * empty. */
short             _setwindow(short __finvert, double __wx1, double __wy1, double __wx2,
                             double __wy2);
/* Convert view to window coordinates. */
struct _wxycoord  _getwindowcoord(short __x, short __y);

/* Colors. */

/* The color index of the drawing functions. Return the old one, or -1. */
short _setcolor(short __color);
short _getcolor(void);
/* In a graphics mode, the color of index 0 (0x00BBGGRR); in a text mode,
 * the background color index. Return the old one. */
long  _setbkcolor(long __color);
long  _getbkcolor(void);
/* Set index __index to __color (0x00BBGGRR). Return the old color, or
 * -1. */
long  _remappalette(short __index, long __color);
/* Set all the colors of the mode. Return nonzero, or 0. */
short _remapallpalette(const long __far *__colors);
/* Select CGA palette 0 to 3 in the 4-color modes. Return the old one,
 * or -1. */
short _selectpalette(short __number);

/* Drawing, in view coordinates. The shapes take a bounding rectangle;
 * __control is _GBORDER or _GFILLINTERIOR. They return nonzero when they
 * drew something, else 0. */

short          _setpixel(short __x, short __y);
short          _getpixel(short __x, short __y);
struct xycoord _moveto(short __x, short __y);
struct xycoord _getcurrentposition(void);
short          _lineto(short __x, short __y);
short          _rectangle(short __control, short __x1, short __y1, short __x2, short __y2);
short          _ellipse(short __control, short __x1, short __y1, short __x2, short __y2);
/* An arc of the ellipse in the rectangle (x1, y1) to (x2, y2), counter
 * clockwise from the ray to (x3, y3) to the ray to (x4, y4). */
short          _arc(short __x1, short __y1, short __x2, short __y2, short __x3, short __y3,
                    short __x4, short __y4);
/* As _arc, with lines to the center. */
short          _pie(short __control, short __x1, short __y1, short __x2, short __y2,
                    short __x3, short __y3, short __x4, short __y4);
short          _polygon(short __control, const struct xycoord __far *__points,
                        short __numpoints);
/* Fill from the point to the pixels of color __boundary. */
short          _floodfill(short __x, short __y, short __boundary);
/* The ends of the last arc or pie, and a point in the pie. Return
 * nonzero, or 0 when no arc was drawn. */
short          _getarcinfo(struct xycoord __far *__start, struct xycoord __far *__end,
                           struct xycoord __far *__fillpoint);
/* Clear the screen, the clip region, or the text window. */
void           _clearscreen(short __area);

/* The fill mask: 8 rows of 8 bits. A 0 bit leaves the pixel as it is. A
 * null mask fills solid. */
void                 _setfillmask(const unsigned char __far *__mask);
unsigned char __far *_getfillmask(unsigned char __far *__mask);
/* The line style: 16 bits, from the high bit. */
void                 _setlinestyle(unsigned short __mask);
unsigned short       _getlinestyle(void);
/* The write mode of lines: _GPSET, _GPRESET, _GAND, _GOR or _GXOR.
 * Return the old one, or -1. */
short                _setwritemode(short __action);
short                _getwritemode(void);

/* Images. */
long _imagesize(short __x1, short __y1, short __x2, short __y2);
void _getimage(short __x1, short __y1, short __x2, short __y2, char __huge *__image);
void _putimage(short __x, short __y, char __huge *__image, short __action);

/* Text, at text rows and columns, in text and graphics modes. */
void           _outtext(const char __far *__text);
/* As _outtext, but control characters show as characters. */
void           _outmem(const char __far *__text, short __length);
short          _settextcolor(short __color);
short          _gettextcolor(void);
/* The cursor shape (start line in the high byte, end line in the low
 * byte). Return the old one. */
short          _settextcursor(short __attr);
short          _gettextcursor(void);
/* Show or hide the cursor (_GCURSORON, _GCURSOROFF). Return the old
 * setting. */
short          _displaycursor(short __toggle);
struct rccoord _settextposition(short __row, short __col);
struct rccoord _gettextposition(void);
void           _settextwindow(short __r1, short __c1, short __r2, short __c2);
void           _gettextwindow(short __far *__r1, short __far *__c1, short __far *__r2,
                              short __far *__c2);
/* Scroll the text window up (more than 0) or down (less than 0). */
void           _scrolltextwindow(short __lines);
/* Wrap text at the edge of the window, or cut it (_GWRAPON,
 * _GWRAPOFF). Return the old setting. */
short          _wrapon(short __option);

/* Font text in graphics modes. This library has no .FON files: it has
 * one font, the 8 x 8 font of the video BIOS, at whole multiples of its
 * size. _registerfonts registers it and returns 1. _setfont takes the
 * h (height) and w (width) options and picks the nearest multiple. */
short          _registerfonts(const char __far *__pathname);
void           _unregisterfonts(void);
short          _setfont(const char __far *__options);
short          _getfontinfo(struct _fontinfo __far *__info);
/* Draw text at the current position, and move the position past it. */
void           _outgtext(const char __far *__text);
/* The width of __text in pixels. */
short          _getgtextextent(const char __far *__text);
/* The direction of font text: (1, 0) across or (0, 1) up. Return the
 * old one. */
struct xycoord _setgtextvector(short __x, short __y);

#ifdef __cplusplus
}
#endif

#endif /* _GRAPH_H_ */
