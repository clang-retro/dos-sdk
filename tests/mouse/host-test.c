/*
 * Host tests for the hardware-free parts of the mouse driver: the packet
 * decoders (mouse/decode.c), the touchpad gestures (mouse/touchpad.c)
 * and the INT 33h pointer state (mouse/pointer.c).
 *
 *   host-test        runs the tests; exits with 1 when one fails
 *   host-test -b     runs a benchmark of the decoders too
 *
 * The round-trip tests encode random reports for each protocol, decode
 * the bytes and compare. Refer to tests/mouse/run-host-tests.sh.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "decode.h"
#include "pointer.h"
#include "touchpad.h"

static int failures, checks;

/* Records the result of check NAME. */
static void check(int ok, const char *name) {
  checks++;
  if (!ok) {
    failures++;
    printf("FAIL %s\n", name);
  }
}

/* ---- Encoders: the bytes that each kind of mouse sends -------------- */

/* Writes a packet for report R in protocol P to OUT. Returns the byte
 * count. MIDDLE_EXTRA makes a Logitech mouse send its fourth byte. */
static int encode(const struct proto *p, const struct ptr_report *r,
                  uint8_t *out) {
  int L = r->buttons & BTN_LEFT ? 1 : 0, R = r->buttons & BTN_RIGHT ? 1 : 0;
  int M = r->buttons & BTN_MIDDLE ? 1 : 0;
  int dx = r->dx, dy = r->dy;
  if (p == &proto_ms || p == &proto_logitech || p == &proto_mswheel) {
    out[0] = (uint8_t)(0x40 | L << 5 | R << 4 | ((dy >> 6) & 3) << 2 |
                       ((dx >> 6) & 3));
    out[1] = (uint8_t)(dx & 0x3f);
    out[2] = (uint8_t)(dy & 0x3f);
    if (p == &proto_logitech) {
      out[3] = (uint8_t)(M << 5);
      return 4;
    }
    if (p == &proto_mswheel) {
      out[3] = (uint8_t)(M << 4 | (r->dz & 0x0f));
      return 4;
    }
    return 3;
  }
  if (p == &proto_msys || p == &proto_sun) {
    out[0] = (uint8_t)(0x80 | (~(L << 2 | M << 1 | R) & 7));
    if (p == &proto_sun) {
      out[1] = (uint8_t)dx;
      out[2] = (uint8_t)-dy;
      return 3;
    }
    out[1] = (uint8_t)(dx / 2);
    out[2] = (uint8_t)(-dy / 2);
    out[3] = (uint8_t)(dx - dx / 2);
    out[4] = (uint8_t)(-dy - (-dy / 2));
    return 5;
  }
  if (p == &proto_mm) {
    out[0] = (uint8_t)(0x80 | (dx >= 0) << 4 | (dy < 0) << 3 | L << 2 |
                       M << 1 | R);
    out[1] = (uint8_t)abs(dx);
    out[2] = (uint8_t)abs(dy);
    return 3;
  }
  /* PS/2 family: +y is up in the packet. */
  out[0] = (uint8_t)(0x08 | (-dy < 0) << 5 | (dx < 0) << 4 | M << 2 |
                     R << 1 | L);
  out[1] = (uint8_t)dx;
  out[2] = (uint8_t)-dy;
  if (p == &proto_imps2) {
    out[3] = (uint8_t)r->dz;
    return 4;
  }
  if (p == &proto_imex) {
    out[3] = (uint8_t)((r->dz & 0x0f) | (r->buttons & BTN_4 ? 0x10 : 0) |
                       (r->buttons & BTN_5 ? 0x20 : 0));
    return 4;
  }
  return 3;
}

/* The limits of each protocol, for random reports. */
struct limits {
  const struct proto *p;
  int dmin, dmax;      /* dx and dy */
  int zmin, zmax;      /* wheel */
  uint8_t buttons;     /* buttons it can report */
};

static const struct limits limits[] = {
  {&proto_ms, -128, 127, 0, 0, BTN_LEFT | BTN_RIGHT},
  {&proto_logitech, -128, 127, 0, 0, BTN_LEFT | BTN_RIGHT | BTN_MIDDLE},
  {&proto_mswheel, -128, 127, -8, 7, BTN_LEFT | BTN_RIGHT | BTN_MIDDLE},
  {&proto_msys, -128, 127, 0, 0, BTN_LEFT | BTN_RIGHT | BTN_MIDDLE},
  {&proto_sun, -127, 127, 0, 0, BTN_LEFT | BTN_RIGHT | BTN_MIDDLE},
  {&proto_mm, -127, 127, 0, 0, BTN_LEFT | BTN_RIGHT | BTN_MIDDLE},
  {&proto_ps2, -255, 255, 0, 0, BTN_LEFT | BTN_RIGHT | BTN_MIDDLE},
  {&proto_imps2, -255, 255, -128, 127, BTN_LEFT | BTN_RIGHT | BTN_MIDDLE},
  {&proto_imex, -255, 255, -8, 7, 0x1f},
};

/* Returns a random number in A..B. */
static int rnd(int a, int b) {
  return a + rand() % (b - a + 1);
}

/* Makes a random report inside limits L. */
static void random_report(const struct limits *l, struct ptr_report *r) {
  r->dx = (int16_t)rnd(l->dmin, l->dmax);
  r->dy = (int16_t)rnd(l->dmin, l->dmax);
  r->dz = (int8_t)rnd(l->zmin, l->zmax);
  r->dw = 0;
  r->buttons = (uint8_t)(rand() & l->buttons);
}

/* Feeds N bytes; adds the reports up in SUM. Returns the report count. */
static int feed_all(struct decoder *d, const uint8_t *b, int n,
                    struct ptr_report *sum) {
  struct ptr_report r;
  int i, count = 0;
  for (i = 0; i < n; i++) {
    if (decoder_feed(d, b[i], &r)) {
      sum->dx = (int16_t)(sum->dx + r.dx);
      sum->dy = (int16_t)(sum->dy + r.dy);
      sum->dz = (int8_t)(sum->dz + r.dz);
      sum->buttons = r.buttons;
      count++;
    }
  }
  return count;
}

/* Encodes and decodes random reports in each protocol. */
static void test_round_trip(void) {
  unsigned i, k;
  for (i = 0; i < sizeof limits / sizeof limits[0]; i++) {
    const struct limits *l = &limits[i];
    struct decoder d;
    int bad = 0;
    decoder_init(&d, l->p, NULL);
    for (k = 0; k < 20000; k++) {
      struct ptr_report in, out = {0, 0, 0, 0, 0};
      uint8_t buf[8];
      int n;
      random_report(l, &in);
      n = encode(l->p, &in, buf);
      feed_all(&d, buf, n, &out);
      if (out.dx != in.dx || out.dy != in.dy || out.dz != in.dz ||
          out.buttons != in.buttons) {
        if (!bad)
          printf("  %s: in %d,%d,%d,%02x out %d,%d,%d,%02x\n", l->p->name,
                 in.dx, in.dy, in.dz, in.buttons, out.dx, out.dy, out.dz,
                 out.buttons);
        bad++;
      }
    }
    check(bad == 0, l->p->name);
    check(d.dropped == 0, "no bytes dropped");
  }
}

/* A Microsoft mouse stream with noise between packets finds the packet
 * start again; the Logitech fourth byte is optional. */
static void test_sync(void) {
  struct decoder d;
  struct ptr_report sum = {0, 0, 0, 0, 0};
  /* Two bytes of a cut packet, then a full packet (dx 5, dy -3). */
  const uint8_t ms[] = {0x05, 0x3d, 0x4c, 0x05, 0x3d};
  /* Logitech: a packet with the middle byte, then one without it. */
  const uint8_t logi[] = {0x40, 0x01, 0x00, 0x20, 0x40, 0x02, 0x00};
  /* Microsoft 3-button: a null packet toggles the middle button. */
  const uint8_t ms3[] = {0x40, 0x00, 0x00, 0x40, 0x00, 0x00};
  const uint8_t syn_bad[] = {0x80, 0x00, 0x00, 0x00};
  /* Two bytes of a PS/2 packet, then a full one (dx 7, dy -2). */
  const uint8_t ps2_cut[] = {0x09, 0x10, 0x08, 0x07, 0x02};
  int n;
  decoder_init(&d, &proto_ms, NULL);
  n = feed_all(&d, ms, sizeof ms, &sum);
  check(n == 1 && sum.dx == 5 && sum.dy == -3, "Microsoft: finds the start");
  check(d.dropped == 2, "Microsoft: drops the cut packet");

  memset(&sum, 0, sizeof sum);
  decoder_init(&d, &proto_logitech, NULL);
  feed_all(&d, logi, 4, &sum);
  check(sum.buttons == BTN_MIDDLE && sum.dx == 1, "Logitech: middle down");
  feed_all(&d, logi + 4, 3, &sum);
  check(sum.buttons == BTN_MIDDLE && sum.dx == 3,
        "Logitech: middle stays down without the fourth byte");

  memset(&sum, 0, sizeof sum);
  decoder_init(&d, &proto_ms3, NULL);
  feed_all(&d, ms3, 3, &sum);
  check(sum.buttons == BTN_MIDDLE, "Microsoft 3-button: null packet presses");
  feed_all(&d, ms3 + 3, 3, &sum);
  check(sum.buttons == 0, "Microsoft 3-button: next null packet releases");

  /* PS/2: a packet that lost a byte, then a pause, then a packet. */
  memset(&sum, 0, sizeof sum);
  decoder_init(&d, &proto_ps2, NULL);
  decoder_gap(&d, 100);
  feed_all(&d, ps2_cut, 2, &sum);
  decoder_gap(&d, 103);
  n = feed_all(&d, ps2_cut + 2, 3, &sum);
  check(n == 1 && sum.dx == 7 && sum.dy == -2 && d.dropped == 2,
        "PS/2: a pause drops a cut packet");

  decoder_init(&d, &proto_synaptics, NULL);
  feed_all(&d, syn_bad, sizeof syn_bad, &sum);
  check(d.pos == 0 && d.dropped == 4, "Synaptics: byte 4 must be 11xx0xxx");
}

/* ---- Touchpads -------------------------------------------------------- */

/* Writes a Synaptics absolute packet with W to OUT. */
static void syn_packet(uint16_t x, uint16_t y, uint8_t z, uint8_t w,
                       uint8_t buttons, uint8_t *out) {
  out[0] = (uint8_t)(0x80 | ((w & 0x0c) << 2) | ((w & 0x02) << 1) |
                     (buttons & 3));
  out[1] = (uint8_t)(((y >> 4) & 0xf0) | ((x >> 8) & 0x0f));
  out[2] = z;
  out[3] = (uint8_t)(0xc0 | ((y >> 7) & 0x20) | ((x >> 8) & 0x10) |
                     ((w & 1) << 2) | (buttons & 3));
  out[4] = (uint8_t)x;
  out[5] = (uint8_t)y;
}

/* Writes an ALPS v2 absolute packet to OUT. */
static void alps_packet(uint16_t x, uint16_t y, uint8_t z, uint8_t buttons,
                        uint8_t *out) {
  out[0] = 0xf8;
  out[1] = (uint8_t)(x & 0x7f);
  out[2] = (uint8_t)((x >> 4) & 0x78);
  out[3] = (uint8_t)(((y >> 3) & 0x70) | (buttons & 7));
  out[4] = (uint8_t)(y & 0x7f);
  out[5] = z;
}

/* The touchpad test: the decoder, the pad and the sum of the reports. */
static struct decoder td;
static struct touchpad tpad;
static struct ptr_report tsum;
static int tclicks[3];   /* presses of left, right, middle */
static uint8_t tbuttons;

/* Adds report R to the touchpad test state. */
static void tp_add(const struct ptr_report *r) {
  int i;
  tsum.dx = (int16_t)(tsum.dx + r->dx);
  tsum.dy = (int16_t)(tsum.dy + r->dy);
  tsum.dz = (int8_t)(tsum.dz + r->dz);
  for (i = 0; i < 3; i++)
    if ((r->buttons & (1 << i)) && !(tbuttons & (1 << i)))
      tclicks[i]++;
  tbuttons = r->buttons;
}

/* Sends one Synaptics sample. */
static void syn(uint16_t x, uint16_t y, uint8_t z, uint8_t w) {
  uint8_t b[6];
  struct ptr_report r;
  int i;
  syn_packet(x, y, z, w, 0, b);
  for (i = 0; i < 6; i++)
    if (decoder_feed(&td, b[i], &r))
      tp_add(&r);
}

/* Counts N timer ticks. */
static void tick(int n) {
  struct ptr_report r;
  while (n--)
    if (touchpad_tick(&tpad, &r))
      tp_add(&r);
}

/* Starts a Synaptics touchpad test. */
static void syn_start(void) {
  touchpad_init(&tpad, 1472, 5472, 0x1fff - 4448, 0x1fff - 1408, 1, 6);
  decoder_init(&td, &proto_synaptics, &tpad);
  memset(&tsum, 0, sizeof tsum);
  memset(tclicks, 0, sizeof tclicks);
  tbuttons = 0;
}

static void test_touchpad(void) {
  int i;
  uint8_t b[6];
  struct ptr_report r;

  /* One finger moves 600 units right and 300 units up: 100 and -50
   * mickeys (1/6). */
  syn_start();
  syn(3000, 3000, 60, 6);
  for (i = 1; i <= 30; i++)
    syn((uint16_t)(3000 + i * 20), (uint16_t)(3000 + i * 10), 60, 6);
  syn(3600, 3300, 0, 0);
  tick(5);
  check(tsum.dx == 100 && tsum.dy == -50, "Synaptics: motion and scale");
  check(tclicks[0] == 0, "Synaptics: a long touch is not a tap");

  /* A tap: a short touch with no motion clicks left; the tick releases. */
  syn_start();
  syn(3000, 3000, 60, 6);
  syn(3002, 3001, 60, 6);
  syn(3002, 3001, 0, 0);
  check(tclicks[0] == 1 && tbuttons == BTN_LEFT, "tap: left down");
  tick(3);
  check(tbuttons == 0, "tap: released after 3 ticks");

  /* Two fingers (W 0) tap: right button. Three (W 1): middle. */
  syn_start();
  syn(3000, 3000, 60, 0);
  syn(3000, 3000, 0, 0);
  tick(3);
  check(tclicks[1] == 1 && tclicks[0] == 0, "two-finger tap: right button");
  syn_start();
  syn(3000, 3000, 60, 1);
  syn(3000, 3000, 0, 0);
  tick(3);
  check(tclicks[2] == 1, "three-finger tap: middle button");

  /* Tap and drag: the button stays down while the second touch moves. */
  syn_start();
  syn(3000, 3000, 60, 6);
  syn(3000, 3000, 0, 0);
  tick(1);
  syn(3000, 3000, 60, 6);
  for (i = 1; i <= 40; i++)
    syn((uint16_t)(3000 + i * 15), 3000, 60, 6);
  tick(10);
  check(tbuttons == BTN_LEFT && tsum.dx == 100, "tap and drag: held");
  syn(3600, 3000, 0, 0);
  check(tbuttons == 0 && tclicks[0] == 1, "tap and drag: released");

  /* Double tap: two clicks. */
  syn_start();
  syn(3000, 3000, 60, 6);
  syn(3000, 3000, 0, 0);
  tick(1);
  syn(3000, 3000, 60, 6);
  syn(3000, 3000, 0, 0);
  tick(1);
  tick(4);
  check(tclicks[0] == 2 && tbuttons == 0, "double tap: two clicks");

  /* Edge scroll: a finger at the right edge moves down 1/2 of the pad:
   * 10 wheel steps (the step is 1/20 of the height). */
  syn_start();
  syn(5400, 4448, 60, 6);
  for (i = 1; i <= 76; i++)
    syn(5400, (uint16_t)(4448 - i * 20), 60, 6);
  syn(5400, 2928, 0, 0);
  check(tsum.dz == 10 && tsum.dx == 0 && tsum.dy == 0,
        "edge scroll: wheel down, no motion");

  /* Two-finger scroll up. */
  syn_start();
  syn(3000, 2000, 60, 0);
  for (i = 1; i <= 30; i++)
    syn(3000, (uint16_t)(2000 + i * 20), 60, 0);
  syn(3000, 2600, 0, 0);
  tick(3);
  check(tsum.dz == -3 && tclicks[1] == 0, "two-finger scroll: wheel up");

  /* A physical button press during a touch is not a tap. */
  syn_start();
  syn_packet(3000, 3000, 60, 6, BTN_LEFT, b);
  for (i = 0; i < 6; i++)
    if (decoder_feed(&td, b[i], &r))
      tp_add(&r);
  syn(3000, 3000, 0, 0);
  tick(3);
  check(tclicks[0] == 1 && tbuttons == 0, "physical button: one click");

  /* Pass-through (W 3): a PS/2 packet of a pointing stick. */
  syn_start();
  {
    uint8_t p[6] = {0x84, 0x08 | 0x10 | 0x01, 0, 0xc4, 0xfb, 0x05};
    for (i = 0; i < 6; i++)
      if (decoder_feed(&td, p[i], &r))
        tp_add(&r);
  }
  check(tsum.dx == -5 && tsum.dy == -5 && tbuttons == BTN_LEFT,
        "Synaptics pass-through: stick packet");

  /* ALPS: motion (2/3 scale, y down) and a hardware tap. */
  touchpad_init(&tpad, 0, 1023, 0, 767, 2, 3);
  tpad.z_touch = 25;
  tpad.z_release = 20;
  tpad.has_w = 0;
  decoder_init(&td, &proto_alps, &tpad);
  memset(&tsum, 0, sizeof tsum);
  memset(tclicks, 0, sizeof tclicks);
  tbuttons = 0;
  for (i = 0; i <= 30; i++) {
    alps_packet((uint16_t)(300 + i * 5), (uint16_t)(400 + i * 3), 50, 0, b);
    for (int k = 0; k < 6; k++)
      if (decoder_feed(&td, b[k], &r))
        tp_add(&r);
  }
  alps_packet(450, 490, 0, 0, b);
  for (i = 0; i < 6; i++)
    if (decoder_feed(&td, b[i], &r))
      tp_add(&r);
  check(tsum.dx == 100 && tsum.dy == 60, "ALPS: motion and scale");
  {
    /* The gesture bit with no finger bit is a tap. */
    uint8_t g[6] = {0xf8, 0x10, 0x01 | 0x10, 0x10, 0x10, 0x00};
    uint8_t e[6] = {0xf8, 0x10, 0x10, 0x10, 0x10, 0x00};
    for (i = 0; i < 6; i++)
      if (decoder_feed(&td, g[i], &r))
        tp_add(&r);
    for (i = 0; i < 6; i++)
      if (decoder_feed(&td, e[i], &r))
        tp_add(&r);
    check(tclicks[0] == 1, "ALPS: hardware tap");
  }
  {
    /* A 3-byte PS/2 packet from the stick between pad packets. */
    uint8_t s[3] = {0x08 | 0x02, 0x04, 0x02};
    memset(&tsum, 0, sizeof tsum);
    for (i = 0; i < 3; i++)
      if (decoder_feed(&td, s[i], &r))
        tp_add(&r);
    check(tsum.dx == 4 && tsum.dy == -2 && (tbuttons & BTN_RIGHT),
          "ALPS: stick packet");
  }
}

/* ---- Bus mice and the pointer state ------------------------------------ */

static void test_bus(void) {
  struct ptr_report r;
  /* dx 0x2f = 47, dy 0xf1 = -15, left and right down (bits low). */
  const uint8_t nib[4] = {0x0f, 0x02, 0x01, 0x4f};
  decode_logibus(nib, &r);
  check(r.dx == 47 && r.dy == -15 && r.buttons == (BTN_LEFT | BTN_RIGHT),
        "Logitech bus");
  decode_inport(0x05, 0xfe, 0x03, &r);
  check(r.dx == -2 && r.dy == 3 && r.buttons == (BTN_LEFT | BTN_MIDDLE),
        "InPort bus");
}

static void test_pointer(void) {
  struct pointer p;
  struct ptr_report r = {0, 0, 0, 0, 0};
  uint8_t ev;
  int i;
  memset(&p, 0, sizeof p);
  p.xgran = 8;
  p.ygran = 8;
  pointer_xrange(&p, 0, 639);
  pointer_yrange(&p, 0, 199);
  pointer_reset(&p);
  check(p.x == 320 && p.y == 100, "pointer: reset to the middle");
  /* 8 mickeys = 8 pixels in X; 16 mickeys = 8 pixels in Y. */
  r.dx = 8;
  r.dy = 16;
  ev = pointer_report(&p, &r);
  check(p.x == 328 && p.y == 108 && ev == EV_MOVE, "pointer: mickey ratio");
  check(pointer_x(&p) == 328 && pointer_y(&p) == 104, "pointer: granularity");
  /* Small motion is kept until it makes a pixel. */
  r.dx = 0;
  r.dy = 1;
  for (i = 0; i < 4; i++)
    pointer_report(&p, &r);
  check(p.y == 110, "pointer: remainder");
  r.dx = 1000;
  r.dy = 0;
  pointer_report(&p, &r);
  check(p.x == 639, "pointer: limit");
  check(p.mickx == 8 + 1000 && p.micky == 20, "pointer: mickey counters");
  r.dx = 32767;
  pointer_report(&p, &r);
  check(p.x == 639, "pointer: no overflow");
  r.dx = r.dy = 0;
  r.buttons = BTN_LEFT | BTN_MIDDLE;
  ev = pointer_report(&p, &r);
  check(ev == (EV_LEFT_DN | EV_MID_DN) && p.press[0].count == 1 &&
            p.press[2].count == 1 && p.press[0].x == 632,
        "pointer: press");
  r.buttons = 0;
  r.dz = -3;
  ev = pointer_report(&p, &r);
  check(ev == (EV_LEFT_UP | EV_MID_UP | EV_WHEEL) && p.wheel == -3 &&
            p.release[2].count == 1,
        "pointer: release and wheel");
  /* Double speed: above the threshold, motion counts twice. */
  pointer_set(&p, 100, 100);
  p.tick_mickeys = 10;
  pointer_tick(&p);
  check(p.speed == 180, "pointer: speed");
  r.dx = 8;
  r.dz = 0;
  pointer_report(&p, &r);
  check(p.x == 116, "pointer: double speed");
  p.sens_x = 25;
  p.speed = 0;
  pointer_set(&p, 100, 100);
  pointer_report(&p, &r);
  check(p.x == 104, "pointer: sensitivity");
}

/* ---- Benchmark --------------------------------------------------------- */

/* Decodes a stream of random packets in each protocol and prints the
 * time for each byte and each report. */
static void bench(void) {
  enum { PACKETS = 200000 };
  static uint8_t stream[PACKETS * 6];
  unsigned i;
  printf("%-24s %10s %10s\n", "protocol", "ns/byte", "ns/report");
  for (i = 0; i < sizeof limits / sizeof limits[0]; i++) {
    const struct limits *l = &limits[i];
    struct decoder d;
    struct ptr_report sum = {0, 0, 0, 0, 0};
    int n = 0, k, reports, rep;
    clock_t t;
    double ns;
    for (k = 0; k < PACKETS; k++) {
      struct ptr_report r;
      random_report(l, &r);
      n += encode(l->p, &r, stream + n);
    }
    decoder_init(&d, l->p, NULL);
    t = clock();
    for (rep = 0, reports = 0; rep < 10; rep++)
      reports += feed_all(&d, stream, n, &sum);
    ns = (double)(clock() - t) * 1e9 / CLOCKS_PER_SEC;
    printf("%-24s %10.2f %10.2f\n", l->p->name, ns / (10.0 * n),
           ns / reports);
  }
}

int main(int argc, char **argv) {
  srand(1);
  test_round_trip();
  test_sync();
  test_touchpad();
  test_bus();
  test_pointer();
  printf("%d checks, %d failed\n", checks, failures);
  if (argc > 1 && strcmp(argv[1], "-b") == 0)
    bench();
  return failures != 0;
}
