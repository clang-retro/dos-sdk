/*
 * MTEST: tests an INT 33h mouse driver.
 *
 *   MTEST API         tests the functions that need no mouse motion: the
 *                     reset, limits, counters, the state functions and
 *                     the cursor in text mode and modes 13h and 12h.
 *   MTEST BENCH       measures the time of a cursor move (remove and
 *                     draw) in text mode and modes 13h, 12h and 4.
 *   MTEST EVENTS s    waits up to s seconds for motion, buttons and the
 *                     wheel (tests/mouse/qemu-mouse.sh sends them), and
 *                     checks the INT 33h answers and the event handler.
 *
 * Each check writes "ok" or "FAIL" and a name. The last line is
 * "ALL PASSED" when no check failed.
 */
#include <dos.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <conio.h>

extern void test_handler(void);
extern volatile int h_calls, h_events, h_ax, h_bx, h_cx, h_dx, h_si, h_di;
extern volatile int h_wheel;

static int failures;

/* Writes the result of check NAME. */
static void check(int ok, const char *name) {
  printf("%s %s\n", ok ? "ok" : "FAIL", name);
  if (!ok)
    failures++;
}

/* The registers of an INT 33h call. */
static union REGS r;
static struct SREGS sr;

/* Calls INT 33h with AX, BX, CX, DX, SI and DI. */
static void m6(int ax, int bx, int cx, int dx, int si, int di) {
  r.x.ax = ax;
  r.x.bx = bx;
  r.x.cx = cx;
  r.x.dx = dx;
  r.x.si = si;
  r.x.di = di;
  int86x(0x33, &r, &r, &sr);
}

/* Calls INT 33h with AX, BX, CX, DX. */
static void m(int ax, int bx, int cx, int dx) {
  m6(ax, bx, cx, dx, 0, 0);
}

/* Sets video mode MODE with the BIOS. */
static void set_mode(int mode) {
  union REGS v;
  v.x.ax = mode;
  int86(0x10, &v, &v);
}

/* Returns the BIOS tick count. */
static unsigned ticks(void) {
  return *(volatile unsigned __far *)MK_FP(0x40, 0x6c);
}

/* Returns the text cell at column C, row R of page 0. */
static unsigned cell(int c, int row) {
  return *(unsigned __far *)MK_FP(0xb800, (row * 80 + c) * 2);
}

/* Returns pixel X, Y of mode 13h. */
static unsigned char pix13(int x, int y) {
  return *(unsigned char __far *)MK_FP(0xa000, y * 320 + x);
}

/* Returns pixel X, Y of CGA mode 4 (2 bits) or 6 (1 bit). */
static unsigned char pixcga(int x, int y, int bpp) {
  int ppb = 8 / bpp;
  unsigned char b = *(unsigned char __far *)MK_FP(
      0xb800, (y & 1) * 0x2000 + (y >> 1) * 80 + x / ppb);
  return (unsigned char)((b >> ((ppb - 1 - x % ppb) * bpp)) & ((1 << bpp) - 1));
}

/* Returns pixel X, Y of mode 12h, from the four planes. */
static unsigned char pix12(int x, int y) {
  unsigned char c = 0;
  int p;
  for (p = 3; p >= 0; p--) {
    outp(0x3ce, 4);
    outp(0x3cf, p);
    c = (unsigned char)((c << 1) |
        ((*(unsigned char __far *)MK_FP(0xa000, y * 80 + x / 8) >>
          (7 - (x & 7))) & 1));
  }
  return c;
}

/* Fills a 32 x 32 area at X, Y of mode 12h with color C (BIOS). */
static void fill12(int x0, int y0, int c) {
  union REGS v;
  int x, y;
  for (y = y0; y < y0 + 32; y++)
    for (x = x0; x < x0 + 32; x++) {
      v.h.ah = 0x0c;
      v.h.al = (unsigned char)c;
      v.h.bh = 0;
      v.x.cx = x;
      v.x.dx = y;
      int86(0x10, &v, &v);
    }
}

static void test_reset(void) {
  m(0, 0, 0, 0);
  check(r.x.ax == 0xffff, "reset: driver present");
  check(r.x.bx == 2 || r.x.bx == 3, "reset: 2 or 3 buttons");
  m(0x24, 0, 0, 0);
  printf("   version %x.%02x type %d irq %d\n", r.h.bh, r.h.bl, r.h.ch,
         r.h.cl);
  check(r.h.bh >= 6, "function 24h: version");
  m(0x26, 0, 0, 0);
  check(r.x.cx == 639 && r.x.dx == 199, "function 26h: 640 x 200 in mode 3");
  m(0x4d, 0, 0, 0);
  check(*(char __far *)MK_FP(sr.es, r.x.di) == 'C', "function 4Dh: copyright");
}

static void test_position(void) {
  m(4, 0, 100, 50);
  m(3, 0, 0, 0);
  check(r.x.cx == 96 && r.x.dx == 48, "functions 04h, 03h: text cell grid");
  m(7, 0, 16, 400);
  m(8, 0, 32, 100);
  m(4, 0, 0, 0);
  m(3, 0, 0, 0);
  check(r.x.cx == 16 && r.x.dx == 32, "functions 07h, 08h: low limits");
  m(4, 0, 1000, 1000);
  m(3, 0, 0, 0);
  check(r.x.cx == 400 && r.x.dx == 96, "functions 07h, 08h: high limits");
  m(0x31, 0, 0, 0);
  check(r.x.ax == 16 && r.x.bx == 32 && r.x.cx == 400 && r.x.dx == 100,
        "function 31h");
  m(0, 0, 0, 0);
  m(0x0b, 0, 0, 0);
  check(r.x.cx == 0 && r.x.dx == 0, "function 0Bh: no motion");
  m(5, 0, 0, 0);
  check(r.x.bx == 0, "function 05h: no press");
}

static void test_state(void) {
  static char buf[512];
  unsigned size;
  m(0x15, 0, 0, 0);
  size = r.x.bx;
  check(size > 0 && size <= sizeof buf, "function 15h: state size");
  m(4, 0, 200, 104);
  sr.es = FP_SEG((void __far *)buf);
  m(0x16, 0, 0, FP_OFF((void __far *)buf));
  m(4, 0, 8, 8);
  m(0x17, 0, 0, FP_OFF((void __far *)buf));
  m(3, 0, 0, 0);
  if (r.x.cx != 200 || r.x.dx != 104)
    printf("   position %d,%d\n", r.x.cx, r.x.dx);
  check(r.x.cx == 200 && r.x.dx == 104, "functions 16h, 17h: save, restore");
  m(0x1a, 30, 70, 40);
  m(0x1b, 0, 0, 0);
  check(r.x.bx == 30 && r.x.cx == 70 && r.x.dx == 40,
        "functions 1Ah, 1Bh: sensitivity");
  m(0x11, 0, 0, 0);
  printf("   wheel API: ax=%04x cx=%04x\n", r.x.ax, r.x.cx);
  sr.es = FP_SEG((void __far *)test_handler);
  m(0x0c, 0, 0x7f, FP_OFF((void __far *)test_handler));
  sr.es = 0;
  m(0x14, 0, 0x1f, 0);
  check(r.x.cx == 0x7f && sr.es == FP_SEG((void __far *)test_handler) &&
            r.x.dx == FP_OFF((void __far *)test_handler),
        "function 14h: swap handlers");
  m(0x0c, 0, 0, 0);
  m(0x20, 0, 0, 0);
  m(0x1f, 0, 0, 0);
  check(r.x.ax == 0x1f, "function 1Fh: disable");
  m(0x20, 0, 0, 0);
  m(0x26, 0, 0, 0);
  check(r.x.bx == 0, "function 20h: enable");
  m(0x1f, 0, 0, 0);
}

static void test_text_cursor(void) {
  unsigned before, shown, written;
  union REGS v;
  set_mode(3);
  m(0, 0, 0, 0);
  *(unsigned __far *)MK_FP(0xb800, (5 * 80 + 10) * 2) = 0x1e41;
  m(4, 0, 80, 40);
  before = cell(10, 5);
  m(1, 0, 0, 0);
  shown = cell(10, 5);
  check(shown == ((before & 0x77ff) ^ 0x7700), "text cursor: drawn");
  m(4, 0, 160, 40);
  check(cell(10, 5) == before && cell(20, 5) != 0x0720 &&
            cell(20, 5) == ((0x0720 & 0x77ff) ^ 0x7700),
        "text cursor: moves");
  /* A BIOS write under the cursor: the hook removes the cursor, then
   * draws it again over the new character. */
  v.h.ah = 2;
  v.h.bh = 0;
  v.h.dh = 5;
  v.h.dl = 20;
  int86(0x10, &v, &v);
  v.x.ax = 0x095a;
  v.x.bx = 0x0017;
  v.x.cx = 1;
  int86(0x10, &v, &v);
  written = cell(20, 5);
  m(2, 0, 0, 0);
  check(cell(20, 5) == 0x175a && written == ((0x175a & 0x77ff) ^ 0x7700),
        "text cursor: INT 10h write under the cursor");
  m(0x0a, 0, 0xffff, 0x7f00);
  m(1, 0, 0, 0);
  check(cell(20, 5) == (0x175a ^ 0x7f00), "function 0Ah: text masks");
  m(2, 0, 0, 0);
  check(cell(20, 5) == 0x175a, "text cursor: hidden");
  m(1, 0, 0, 0);
  m6(0x10, 0, 150, 30, 170, 50);
  check(cell(20, 5) == 0x175a, "function 10h: exclusion area");
  m(2, 0, 0, 0);
}

static void test_mode13(void) {
  int x, y;
  set_mode(0x13);
  m(0, 0, 0, 0);
  m(0x26, 0, 0, 0);
  check(r.x.cx == 639 && r.x.dx == 199, "mode 13h: 640 x 200 virtual");
  for (y = 40; y < 80; y++)
    for (x = 90; x < 130; x++)
      *(unsigned char __far *)MK_FP(0xa000, y * 320 + x) = 4;
  m(4, 0, 200, 50);
  m(1, 0, 0, 0);
  check(pix13(101, 51) == 15 && pix13(100, 50) == 0 && pix13(115, 50) == 4,
        "mode 13h: cursor drawn");
  m(2, 0, 0, 0);
  check(pix13(101, 51) == 4 && pix13(100, 50) == 4, "mode 13h: cursor removed");
}

/* Tests the cursor in CGA mode MODE (4: 2 bits, 6: 1 bit). The cursor
 * covers a filled area and then the left edge of the screen. */
static void test_cga(int mode) {
  int bpp = mode == 4 ? 2 : 1, white = mode == 4 ? 3 : 1, fill = 1;
  int xs = mode == 4 ? 2 : 1, x, y, ok;
  char name[40];
  set_mode(mode);
  m(0, 0, 0, 0);
  for (y = 40; y < 80; y++)
    for (x = 80; x < 120; x += 8 / bpp)
      *(unsigned char __far *)MK_FP(0xb800, (y & 1) * 0x2000 + (y >> 1) * 80 +
                                    x / (8 / bpp)) =
          (unsigned char)(bpp == 2 ? 0x55 : 0xff);
  m(4, 0, 91 * xs, 50);
  m(1, 0, 0, 0);
  ok = pixcga(92, 51, bpp) == white && pixcga(91, 50, bpp) == 0 &&
       pixcga(106, 50, bpp) == fill;
  sprintf(name, "mode %02xh: cursor drawn", mode);
  check(ok, name);
  m(2, 0, 0, 0);
  ok = pixcga(92, 51, bpp) == fill && pixcga(91, 50, bpp) == fill;
  sprintf(name, "mode %02xh: cursor removed", mode);
  check(ok, name);
  /* At X 0 with a hot spot of 4, 4 columns are off the screen. */
  {
    static unsigned short masks[32];
    for (x = 0; x < 16; x++) {
      masks[x] = 0;
      masks[16 + x] = 0xffff;
    }
    sr.es = FP_SEG((void __far *)masks);
    m(9, 4, 0, FP_OFF((void __far *)masks));
  }
  m(4, 0, 0, 100);
  m(1, 0, 0, 0);
  ok = pixcga(0, 100, bpp) == white && pixcga(11, 115, bpp) == white &&
       pixcga(12, 100, bpp) == 0 && pixcga(639 / xs, 100, bpp) == 0;
  m(2, 0, 0, 0);
  ok = ok && pixcga(0, 100, bpp) == 0;
  sprintf(name, "mode %02xh: cursor at the left edge", mode);
  check(ok, name);
}

static void test_mode12(void) {
  set_mode(0x12);
  m(0, 0, 0, 0);
  m(0x26, 0, 0, 0);
  check(r.x.cx == 639 && r.x.dx == 479, "mode 12h: 640 x 480");
  fill12(300, 200, 2);
  m(4, 0, 304, 204);
  m(1, 0, 0, 0);
  check(pix12(305, 205) == 15 && pix12(304, 204) == 0 && pix12(319, 204) == 2,
        "mode 12h: cursor drawn");
  m(2, 0, 0, 0);
  check(pix12(305, 205) == 2 && pix12(304, 204) == 2, "mode 12h: cursor removed");
  set_mode(3);
}

/* Waits up to SECS seconds for the motion and button events that the
 * host sends, then checks them. */
static void test_events(int secs) {
  int x0, y0, buttons, wheel, done = 0;
  long right = 0, left = 0, down = 0, up = 0;
  int wheel_up = 0, wheel_down = 0, h_wheel_seen;
  unsigned press[3] = {0, 0, 0}, rel[3] = {0, 0, 0};
  unsigned start = ticks(), limit = (unsigned)(secs * 18);
  int i;
  m(0, 0, 0, 0);
  buttons = r.x.bx;
  m(0x11, 0, 0, 0);
  wheel = r.x.ax == 0x574d && (r.x.cx & 1);
  sr.es = FP_SEG((void __far *)test_handler);
  m(0x0c, 0, 0xff, FP_OFF((void __far *)test_handler));
  m(3, 0, 0, 0);
  x0 = r.x.cx;
  y0 = r.x.dx;
  printf("   buttons %d, wheel %d, start %d,%d\n", buttons, wheel, x0, y0);
  while (!done && (unsigned)(ticks() - start) < limit) {
    signed char w;
    m(3, 0, 0, 0);
    w = (signed char)r.h.bh;
    if (r.x.cx > x0) right += r.x.cx - x0;
    if (r.x.cx < x0) left += x0 - r.x.cx;
    if (r.x.dx > y0) down += r.x.dx - y0;
    if (r.x.dx < y0) up += y0 - r.x.dx;
    x0 = r.x.cx;
    y0 = r.x.dx;
    if (w > 0) wheel_down += w;
    if (w < 0) wheel_up -= w;
    for (i = 0; i < 3; i++) {
      m(5, i, 0, 0);
      press[i] += r.x.bx;
      m(6, i, 0, 0);
      rel[i] += r.x.bx;
    }
    done = right && left && down && up && press[0] && rel[0] && press[1] &&
           rel[1] && (buttons < 3 || (press[2] && rel[2])) &&
           (!wheel || (wheel_up && wheel_down));
  }
  h_wheel_seen = h_wheel;
  m(0x0c, 0, 0, 0);
  printf("   right %ld left %ld down %ld up %ld\n", right, left, down, up);
  printf("   press %u %u %u release %u %u %u wheel +%d -%d\n", press[0],
         press[1], press[2], rel[0], rel[1], rel[2], wheel_down, wheel_up);
  printf("   handler: %d calls, events %02x, wheel %d\n", h_calls, h_events,
         h_wheel_seen);
  check(right && left && down && up, "motion: all four directions");
  check(press[0] && rel[0], "left button");
  check(press[1] && rel[1], "right button");
  if (buttons >= 3)
    check(press[2] && rel[2], "middle button");
  if (wheel)
    check(wheel_up && wheel_down, "wheel: both directions");
  check(h_calls > 0 && (h_events & 0x1f) == 0x1f, "event handler");
  if (buttons >= 3)
    check((h_events & 0x60) == 0x60, "event handler: middle button");
  if (wheel)
    check((h_events & 0x80) && h_wheel_seen != 0, "event handler: wheel");
}

/* Measures N cursor moves in video mode MODE and prints the time of one
 * move in microseconds. */
static void bench_mode(int mode, int n) {
  unsigned t0;
  long us;
  int i;
  set_mode(mode);
  m(0x1f, 0, 0, 0);  /* no motion from the host */
  m(0, 0, 0, 0);
  m(1, 0, 0, 0);
  t0 = ticks();
  while (ticks() == t0)
    ;
  t0 = ticks();
  for (i = 0; i < n; i++)
    m(4, 0, 100 + (i & 63) * 3, 50 + (i & 31) * 2);
  us = (long)(unsigned)(ticks() - t0) * 54925L / n;
  m(2, 0, 0, 0);
  m(0x20, 0, 0, 0);
  set_mode(3);
  printf("mode %02xh: %ld us for each move (%d moves)\n", mode, us, n);
}

int main(int argc, char **argv) {
  if (argc > 1 && strcmp(argv[1], "BENCH") == 0) {
    bench_mode(3, 20000);
    bench_mode(0x13, 2000);
    bench_mode(0x12, 2000);
    bench_mode(0x04, 2000);
    return 0;
  }
  if (argc > 1 && strcmp(argv[1], "EVENTS") == 0) {
    test_events(argc > 2 ? atoi(argv[2]) : 30);
  } else {
    /* Function 1Fh stops the motion, which the host can send at any
     * time, so the positions stay as the tests set them. */
    m(0x1f, 0, 0, 0);
    test_reset();
    test_position();
    test_state();
    test_text_cursor();
    test_mode13();
    test_mode12();
    test_cga(4);
    test_cga(6);
    set_mode(3);
    m(0x20, 0, 0, 0);
  }
  if (!failures)
    printf("ALL PASSED\n");
  return failures != 0;
}
