/*
 * The video geometry and the mouse cursor. The cursor is drawn in
 * software: in text modes it changes the character and attribute of one
 * cell; in the CGA, EGA, VGA and MCGA graphics modes it changes 16 x 16
 * pixels and keeps the old memory bytes to put them back.
 *
 * All graphics modes use one engine. A struct gfx gives the memory
 * layout: the bits for each pixel, the number of planes and if the
 * lines interleave as on a CGA. For each cursor row the engine makes the
 * two masks as bytes that line up with video memory, then changes each
 * byte with one read and one write: new = (old & keep) ^ flip. This
 * keeps the accesses to video memory and to the EGA and VGA registers,
 * which are slow, to a minimum.
 */
#include "driver.h"

/* One graphics memory layout. */
struct gfx {
  uint8_t bpp;     /* bits for each pixel in one plane: 1, 2 or 8 */
  uint8_t planes;  /* 4 for the EGA and VGA planar modes, else 1 */
  uint8_t white;   /* the pixel bits that the cursor mask inverts */
  uint8_t cga;     /* even lines at offset 0, odd lines at 2000h */
};

/* The most memory bytes that one cursor row covers (16 pixels of 8 bits;
 * 2 bits: 5 bytes; 1 bit: 3 bytes). */
#define ROW_BYTES 16

/* The current video mode. */
static struct {
  uint8_t mode;
  uint8_t text;          /* 1 in text modes */
  uint16_t seg;          /* video memory segment */
  uint16_t pitch;        /* bytes in one line (graphics) or row (text) */
  uint16_t width, height;/* pixels (graphics) or cells (text) */
  uint8_t xshift;        /* virtual X >> xshift = pixel or cell */
  uint8_t yshift;        /* virtual Y >> yshift = pixel or cell */
  uint16_t maxx, maxy;   /* the largest virtual coordinates */
  const struct gfx *gfx; /* NULL: no cursor in this mode */
  uint8_t vga;           /* the GC registers can be read */
} vid;

/* The cursor. */
uint8_t cursor_drawn;           /* the cursor is on the screen */
static int8_t level = -1;       /* shown when 0 (functions 01h, 02h) */
static uint16_t page_set;       /* function 1Dh page, or 0xffff: BIOS page */
static uint16_t text_smask = 0x77ff, text_cmask = 0x7700;
static int16_t hot_x, hot_y;
static uint16_t masks[32];      /* 16 screen mask, 16 cursor mask rows */
static uint8_t excl;            /* the exclusion area is set */
static int16_t ex1, ey1, ex2, ey2;
/* What the cursor covers. */
static uint16_t drawn_ofs;      /* text: the offset of the cell */
static uint16_t saved_cell;
static int16_t drawn_x, drawn_y;/* graphics: the top-left pixel */
static uint8_t saved[256];      /* graphics: the memory bytes */

/* The default arrow, with the hot spot at its tip. */
static const uint16_t arrow[32] = {
  0x3fff, 0x1fff, 0x0fff, 0x07ff, 0x03ff, 0x01ff, 0x00ff, 0x007f,
  0x003f, 0x001f, 0x01ff, 0x10ff, 0x30ff, 0xf87f, 0xf87f, 0xfc3f,
  0x0000, 0x4000, 0x6000, 0x7000, 0x7800, 0x7c00, 0x7e00, 0x7f00,
  0x7f80, 0x7c00, 0x6c00, 0x4600, 0x0600, 0x0300, 0x0300, 0x0000};

/* Returns the start offset of the visible page. */
static uint16_t page_offset(void) {
  if (page_set != 0xffff)
    return (uint16_t)(page_set * *(uint16_t __far *)MK_FP(0x40, 0x4c));
  return *(uint16_t __far *)MK_FP(0x40, 0x4e);
}

/* Returns the address of byte OFS of the visible page. */
static uint8_t __far *vmem(uint16_t ofs) {
  return (uint8_t __far *)MK_FP(vid.seg, (uint16_t)(page_offset() + ofs));
}

/* ---- The graphics engine --------------------------------------------- */

/* The masks of each cursor row as memory bytes: row_keep (1 keeps the
 * bit) and row_flip (1 inverts it). row_first is the memory byte of the
 * first mask byte; row_n the number of bytes. */
static uint8_t row_keep[16][ROW_BYTES], row_flip[16][ROW_BYTES];
static int16_t row_first;
static uint8_t row_n;

/* The graphics controller registers that the cursor changes. A VGA can
 * read them; for an EGA, planar_end() puts the BIOS values. */
static const uint8_t gc_regs[] = {1, 3, 4, 5, 8};
static uint8_t gc_saved[9], gc_index, seq_index, seq_mask;

/* Sets graphics controller register I to V. */
static void gc(uint8_t i, uint8_t v) {
  outp(0x3ce, i);
  outp(0x3cf, v);
}

/* Keeps the registers, then sets write mode 0 with no set/reset and no
 * logic function, so a CPU write goes to the planes as it is. */
static void planar_begin(void) {
  unsigned i;
  if (vid.vga) {
    gc_index = (uint8_t)inp(0x3ce);
    seq_index = (uint8_t)inp(0x3c4);
    for (i = 0; i < sizeof gc_regs; i++) {
      outp(0x3ce, gc_regs[i]);
      gc_saved[gc_regs[i]] = (uint8_t)inp(0x3cf);
    }
    outp(0x3c4, 2);
    seq_mask = (uint8_t)inp(0x3c5);
  } else {
    gc_index = seq_index = 0;
    for (i = 0; i < sizeof gc_saved; i++)
      gc_saved[i] = 0;
    gc_saved[8] = 0xff;
    seq_mask = 0x0f;
  }
  gc(1, 0);
  gc(3, 0);
  gc(5, 0);
  gc(8, 0xff);
}

/* Puts back the registers that planar_begin() changed. */
static void planar_end(void) {
  unsigned i;
  for (i = 0; i < sizeof gc_regs; i++)
    gc(gc_regs[i], gc_saved[gc_regs[i]]);
  outp(0x3c4, 2);
  outp(0x3c5, seq_mask);
  outp(0x3c4, seq_index);
  outp(0x3ce, gc_index);
}

/* Returns the offset of memory byte B of pixel line Y. */
static uint16_t line_ofs(const struct gfx *g, uint16_t y, int16_t b) {
  if (g->cga)
    return (uint16_t)((y & 1) * 0x2000 + (y >> 1) * vid.pitch + b);
  return (uint16_t)(y * vid.pitch + b);
}

/* Makes the row masks for the cursor at drawn_x. */
static void make_masks(const struct gfx *g) {
  uint8_t ppb = (uint8_t)(8 / g->bpp);           /* pixels in a byte */
  uint8_t pmask = (uint8_t)((1 << g->bpp) - 1);  /* bits of one pixel */
  int16_t first = (int16_t)(drawn_x >= 0 ? drawn_x / ppb
                                          : -((ppb - 1 - drawn_x) / ppb));
  uint8_t xoff = (uint8_t)(drawn_x - first * ppb);
  uint8_t r, c;
  row_first = first;
  row_n = (uint8_t)((xoff + 15) / ppb + 1);
  for (r = 0; r < 16; r++) {
    for (c = 0; c < row_n; c++) {
      row_keep[r][c] = 0xff;
      row_flip[r][c] = 0;
    }
    for (c = 0; c < 16; c++) {
      uint16_t bit = (uint16_t)(0x8000u >> c);
      uint16_t pos = (uint16_t)((xoff + c) * g->bpp);
      uint8_t shift = (uint8_t)(8 - g->bpp - (pos & 7));
      if (!(masks[r] & bit))
        row_keep[r][pos >> 3] &= (uint8_t)~(pmask << shift);
      if (masks[16 + r] & bit)
        row_flip[r][pos >> 3] |= (uint8_t)((g->white & pmask) << shift);
    }
  }
}

/* Draws (DRAW 1) or removes (DRAW 0) the cursor at drawn_x, drawn_y.
 * saved[] keeps byte ((r * planes + plane) * row_n + i). */
static void gfx_apply(const struct gfx *g, uint8_t draw) {
  uint8_t plane, r, i;
  if (g->planes > 1)
    planar_begin();
  for (plane = 0; plane < g->planes; plane++) {
    if (g->planes > 1) {
      gc(4, plane);
      outp(0x3c4, 2);
      outp(0x3c5, 1 << plane);
    }
    for (r = 0; r < 16; r++) {
      int16_t y = (int16_t)(drawn_y + r);
      uint8_t *save = &saved[(r * g->planes + plane) * row_n];
      if (y < 0 || y >= (int16_t)vid.height)
        continue;
      for (i = 0; i < row_n; i++) {
        int16_t b = (int16_t)(row_first + i);
        uint8_t __far *p;
        if (b < 0 || b >= (int16_t)vid.pitch)
          continue;
        p = vmem(line_ofs(g, (uint16_t)y, b));
        if (draw) {
          uint8_t old = *p;
          save[i] = old;
          *p = (uint8_t)((old & row_keep[r][i]) ^ row_flip[r][i]);
        } else {
          *p = save[i];
        }
      }
    }
  }
  if (g->planes > 1)
    planar_end();
}

/* bpp, planes, white, cga */
static const struct gfx gfx_cga2 = {2, 1, 3, 1};
static const struct gfx gfx_cga1 = {1, 1, 1, 1};
static const struct gfx gfx_lin8 = {8, 1, 15, 0};
static const struct gfx gfx_planar = {1, 4, 1, 0};

/* One graphics mode: its number, size, bytes per line and layout. */
struct gmode {
  uint8_t mode;
  uint16_t width, height, pitch;
  const struct gfx *gfx;
};

static const struct gmode gmodes[] = {
  {0x04, 320, 200, 80, &gfx_cga2},  {0x05, 320, 200, 80, &gfx_cga2},
  {0x06, 640, 200, 80, &gfx_cga1},  {0x0d, 320, 200, 40, &gfx_planar},
  {0x0e, 640, 200, 80, &gfx_planar}, {0x0f, 640, 350, 80, &gfx_planar},
  {0x10, 640, 350, 80, &gfx_planar}, {0x11, 640, 480, 80, &gfx_planar},
  {0x12, 640, 480, 80, &gfx_planar}, {0x13, 320, 200, 320, &gfx_lin8},
};

/* ---- Video mode ------------------------------------------------------- */

void video_detect(void) {
  uint8_t mode = (uint8_t)(*(uint8_t __far *)MK_FP(0x40, 0x49) & 0x7f);
  unsigned i;
  vid.mode = mode;
  vid.gfx = 0;
  vid.xshift = 0;
  vid.yshift = 0;
  if (mode <= 3 || mode == 7 || mode > 0x13) {
    /* Text, or a mode that this driver does not know (it is taken as
     * text, so the program gets the coordinates of a text screen). */
    uint8_t rows = *(uint8_t __far *)MK_FP(0x40, 0x84);
    vid.text = 1;
    vid.seg = mode == 7 ? 0xb000 : 0xb800;
    vid.width = *(uint16_t __far *)MK_FP(0x40, 0x4a);
    if (vid.width == 0)
      vid.width = 80;
    vid.height = (uint16_t)(rows >= 24 && rows < 100 ? rows + 1 : 25);
    vid.pitch = (uint16_t)(vid.width * 2);
    vid.xshift = vid.width >= 80 ? 3 : 4;
    vid.yshift = 3;
    vid.maxx = (uint16_t)((vid.width << vid.xshift) - 1);
    vid.maxy = (uint16_t)((vid.height << 3) - 1);
    if (mode > 0x13)
      vid.text = 2; /* unknown: no cursor */
    return;
  }
  vid.text = 0;
  vid.seg = mode < 0x0d ? 0xb800 : 0xa000;
  vid.width = 640;
  vid.height = 200;
  vid.pitch = 80;
  for (i = 0; i < sizeof gmodes / sizeof gmodes[0]; i++) {
    if (gmodes[i].mode == mode) {
      vid.width = gmodes[i].width;
      vid.height = gmodes[i].height;
      vid.pitch = gmodes[i].pitch;
      vid.gfx = gmodes[i].gfx;
    }
  }
  vid.xshift = vid.width == 320 ? 1 : 0;
  vid.maxx = (uint16_t)((vid.width << vid.xshift) - 1);
  vid.maxy = (uint16_t)(vid.height - 1);
}

uint16_t video_maxx(void) { return vid.maxx; }
uint16_t video_maxy(void) { return vid.maxy; }
uint8_t video_text(void) { return vid.text; }
uint8_t video_xshift(void) { return vid.xshift; }
uint8_t video_yshift(void) { return vid.yshift; }

/* Sets the VGA flag: the GC registers can be read. Init code. */
void video_set_vga(uint8_t vga) { vid.vga = vga; }

/* ---- Drawing ---------------------------------------------------------- */

/* Puts back what the cursor covers. */
static void remove(void) {
  if (!cursor_drawn)
    return;
  cursor_drawn = 0;
  if (vid.text)
    *(uint16_t __far *)vmem(drawn_ofs) = saved_cell;
  else
    gfx_apply(vid.gfx, 0);
}

/* Returns 1 when the pointer is in the exclusion area. */
static uint8_t excluded(void) {
  return excl && ptr.x >= ex1 && ptr.x <= ex2 && ptr.y >= ey1 && ptr.y <= ey2;
}

/* Draws the cursor at the pointer position. */
static void draw(void) {
  const struct gfx *g = vid.gfx;
  if (vid.text == 1) {
    uint16_t col = (uint16_t)(pointer_x(&ptr) >> vid.xshift);
    uint16_t row = (uint16_t)(pointer_y(&ptr) >> vid.yshift);
    uint16_t __far *p;
    if (col >= vid.width || row >= vid.height)
      return;
    drawn_ofs = (uint16_t)(row * vid.pitch + col * 2);
    p = (uint16_t __far *)vmem(drawn_ofs);
    saved_cell = *p;
    *p = (uint16_t)((saved_cell & text_smask) ^ text_cmask);
    cursor_drawn = 1;
    return;
  }
  if (vid.text || !g)
    return;
  drawn_x = (int16_t)((pointer_x(&ptr) >> vid.xshift) - hot_x);
  drawn_y = (int16_t)(pointer_y(&ptr) - hot_y);
  make_masks(g);
  gfx_apply(g, 1);
  cursor_drawn = 1;
}

/* Draws the cursor again if it must be on the screen. */
static void refresh(void) {
  remove();
  if (level >= 0 && !excluded())
    draw();
}

/* ---- The INT 33h cursor functions ------------------------------------ */

void cursor_reset(void) {
  unsigned i;
  remove();
  level = -1;
  excl = 0;
  page_set = 0xffff;
  text_smask = 0x77ff;
  text_cmask = 0x7700;
  hot_x = hot_y = 0;
  for (i = 0; i < 32; i++)
    masks[i] = arrow[i];
}

void cursor_show(void) {
  excl = 0;
  if (level < 0)
    level++;
  refresh();
}

void cursor_hide(void) {
  if (level > -127)
    level--;
  refresh();
}

int8_t cursor_level(void) { return level; }

void cursor_moved(void) {
  if (level >= 0)
    refresh();
}

void cursor_text(uint16_t type, uint16_t smask, uint16_t cmask) {
  /* The hardware cursor (type 1) is shown as the software cursor. */
  if (type == 0) {
    text_smask = smask;
    text_cmask = cmask;
  } else {
    text_smask = 0x77ff;
    text_cmask = 0x7700;
  }
  refresh();
}

void cursor_graphics(int16_t hx, int16_t hy, const uint16_t __far *m) {
  unsigned i;
  remove();
  hot_x = hx;
  hot_y = hy;
  for (i = 0; i < 32; i++)
    masks[i] = m[i];
  refresh();
}

void cursor_exclude(int16_t x1, int16_t y1, int16_t x2, int16_t y2) {
  excl = 1;
  ex1 = x1 < x2 ? x1 : x2;
  ex2 = x1 < x2 ? x2 : x1;
  ey1 = y1 < y2 ? y1 : y2;
  ey2 = y1 < y2 ? y2 : y1;
  refresh();
}

void video_page(uint16_t page) {
  remove();
  page_set = page;
  refresh();
}

uint16_t video_get_page(void) {
  return page_set != 0xffff ? page_set
                            : *(uint8_t __far *)MK_FP(0x40, 0x62);
}

/* ---- The INT 10h hook ------------------------------------------------- */

static uint8_t mode_change;

/* Returns 1 when INT 10h function AH can change the screen under the
 * cursor, or read it. */
static uint8_t touches_screen(uint8_t ah) {
  static const uint8_t fn[] = {0x00, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0a,
                               0x0c, 0x0d, 0x0e, 0x11, 0x13, 0x4f};
  unsigned i;
  for (i = 0; i < sizeof fn; i++)
    if (fn[i] == ah)
      return 1;
  return 0;
}

/* Called before the BIOS does an INT 10h call (entry.S). */
void video_pre(void) {
  struct frame __far *f = cur_frame();
  uint8_t ah = (uint8_t)(f->ax >> 8);
  if (ah == 0x00 || ah == 0x11 || f->ax == 0x4f02)
    mode_change = 1;
  if (touches_screen(ah))
    remove();
}

/* Called after the BIOS did an INT 10h call (entry.S). */
void video_post(void) {
  if (mode_change) {
    mode_change = 0;
    video_detect();
  }
  if (!cursor_drawn && level >= 0 && !excluded())
    draw();
}
