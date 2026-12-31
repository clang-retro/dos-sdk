/*
 * Packet decoders for serial, PS/2 and bus mice and for touchpads. Refer
 * to docs/mouse/protocols.md for the packet layouts.
 */
#include "decode.h"
#include "touchpad.h"

/* Sign-extends the low 4 bits of V. */
static int8_t nibble(uint8_t v) {
  return (int8_t)((v & 7) - (v & 8));
}

/* Sign-extends a 9-bit PS/2 delta: LOW and the sign bit SIGN. */
static int16_t ps2_delta(uint8_t low, uint8_t sign) {
  return sign ? (int16_t)low - 256 : (int16_t)low;
}

/* Fills R from a standard PS/2 header and two delta bytes. */
static void ps2_basic(uint8_t b0, uint8_t bx, uint8_t by,
                      struct ptr_report *r) {
  r->dx = ps2_delta(bx, b0 & 0x10);
  r->dy = (int16_t)-ps2_delta(by, b0 & 0x20);
  r->dz = 0;
  r->dw = 0;
  r->buttons = b0 & 7;
}

/* ---- Serial protocols ------------------------------------------------ */

/* Microsoft: 01LRYYXX 00XXXXXX 00YYYYYY. The middle button, if the
 * protocol has one, comes from the extra byte and stays in d->buttons. */
static uint8_t dec_ms(struct decoder *d, struct ptr_report *r) {
  const uint8_t *b = d->buf;
  r->dx = (int8_t)(((b[0] & 0x03) << 6) | (b[1] & 0x3f));
  r->dy = (int8_t)(((b[0] & 0x0c) << 4) | (b[2] & 0x3f));
  r->dz = 0;
  r->dw = 0;
  r->buttons = (uint8_t)(((b[0] & 0x20) ? BTN_LEFT : 0) |
                         ((b[0] & 0x10) ? BTN_RIGHT : 0) |
                         (d->buttons & BTN_MIDDLE));
  d->buttons = r->buttons;
  return 1;
}

/* Microsoft with a middle button that sends a packet with no motion and
 * no change of the other buttons. Each such packet toggles the middle. */
static uint8_t dec_ms3(struct decoder *d, struct ptr_report *r) {
  uint8_t old = d->buttons;
  dec_ms(d, r);
  if (r->dx == 0 && r->dy == 0 &&
      (r->buttons & (BTN_LEFT | BTN_RIGHT)) == (old & (BTN_LEFT | BTN_RIGHT)))
    r->buttons ^= BTN_MIDDLE;
  d->buttons = r->buttons;
  return 1;
}

/* Logitech: an extra byte 00M00000 gives the middle button. */
static uint8_t ext_logitech(struct decoder *d, uint8_t byte,
                            struct ptr_report *r) {
  uint8_t b = (uint8_t)((d->buttons & ~BTN_MIDDLE) |
                        ((byte & 0x20) ? BTN_MIDDLE : 0));
  if (b == d->buttons)
    return 0;
  d->buttons = b;
  r->dx = r->dy = 0;
  r->dz = r->dw = 0;
  r->buttons = b;
  return 1;
}

/* IntelliMouse serial: the extra byte 00?MZZZZ gives the middle button
 * and the wheel (4-bit signed, + is toward the user). */
static uint8_t ext_mswheel(struct decoder *d, uint8_t byte,
                           struct ptr_report *r) {
  uint8_t b = (uint8_t)((d->buttons & ~BTN_MIDDLE) |
                        ((byte & 0x10) ? BTN_MIDDLE : 0));
  int8_t z = nibble(byte);
  if (b == d->buttons && z == 0)
    return 0;
  d->buttons = b;
  r->dx = r->dy = 0;
  r->dz = z;
  r->dw = 0;
  r->buttons = b;
  return 1;
}

/* Mouse Systems header 10000LMR, buttons active low. */
static uint8_t msys_buttons(uint8_t b0) {
  uint8_t n = (uint8_t)~b0;
  return (uint8_t)(((n & 4) ? BTN_LEFT : 0) | ((n & 2) ? BTN_MIDDLE : 0) |
                   ((n & 1) ? BTN_RIGHT : 0));
}

/* Mouse Systems, 5 bytes: header, X1, Y1, X2, Y2 (signed, +y is up). */
static uint8_t dec_msys(struct decoder *d, struct ptr_report *r) {
  const uint8_t *b = d->buf;
  r->dx = (int16_t)((int8_t)b[1] + (int8_t)b[3]);
  r->dy = (int16_t)-((int8_t)b[2] + (int8_t)b[4]);
  r->dz = r->dw = 0;
  r->buttons = d->buttons = msys_buttons(b[0]);
  return 1;
}

/* Sun: the first 3 bytes of the Mouse Systems packet. */
static uint8_t dec_sun(struct decoder *d, struct ptr_report *r) {
  const uint8_t *b = d->buf;
  r->dx = (int8_t)b[1];
  r->dy = (int16_t)-(int8_t)b[2];
  r->dz = r->dw = 0;
  r->buttons = d->buttons = msys_buttons(b[0]);
  return 1;
}

/* MM Series: 100XYLMR, then the X and Y size (7 bits). X set means +x;
 * Y set means up. */
static uint8_t dec_mm(struct decoder *d, struct ptr_report *r) {
  const uint8_t *b = d->buf;
  r->dx = (b[0] & 0x10) ? (int16_t)b[1] : (int16_t)-b[1];
  r->dy = (b[0] & 0x08) ? (int16_t)-b[2] : (int16_t)b[2];
  r->dz = r->dw = 0;
  r->buttons = d->buttons =
      (uint8_t)(((b[0] & 4) ? BTN_LEFT : 0) | ((b[0] & 2) ? BTN_MIDDLE : 0) |
                ((b[0] & 1) ? BTN_RIGHT : 0));
  return 1;
}

/* ---- PS/2 protocols -------------------------------------------------- */

static uint8_t dec_ps2(struct decoder *d, struct ptr_report *r) {
  ps2_basic(d->buf[0], d->buf[1], d->buf[2], r);
  d->buttons = r->buttons;
  return 1;
}

/* IntelliMouse: byte 4 is the wheel, 8-bit signed. */
static uint8_t dec_imps2(struct decoder *d, struct ptr_report *r) {
  dec_ps2(d, r);
  r->dz = (int8_t)d->buf[3];
  return 1;
}

/* IntelliMouse Explorer: byte 4 is 00BAZZZZ: buttons 5 and 4, and the
 * wheel (4-bit signed). */
static uint8_t dec_imex(struct decoder *d, struct ptr_report *r) {
  uint8_t b3 = d->buf[3];
  dec_ps2(d, r);
  r->dz = nibble(b3);
  r->buttons |= (uint8_t)(((b3 & 0x10) ? BTN_4 : 0) | ((b3 & 0x20) ? BTN_5 : 0));
  d->buttons = r->buttons;
  return 1;
}

/* ---- Touchpads -------------------------------------------------------- */

/* Gives one sample to the gesture engine, or makes a report of the
 * buttons alone when the decoder has no engine. */
static uint8_t to_touchpad(struct decoder *d, const struct touch_sample *s,
                           struct ptr_report *r) {
  if (d->tp)
    return touchpad_update(d->tp, s, r);
  r->dx = r->dy = 0;
  r->dz = r->dw = 0;
  r->buttons = s->buttons;
  return 1;
}

/* Synaptics absolute mode: a 6-byte packet starts 10xx0xxx and byte 4
 * is 11xx0xxx. */
static uint8_t len_synaptics(uint8_t first) {
  return (first & 0xc8) == 0x80 ? 6 : 0;
}

/* Synaptics, absolute mode with W. W 0 is two fingers, W 1 is three or
 * more, W 3 is a packet from a pass-through device (a pointing stick),
 * W 4 to 15 is the width of one finger. */
static uint8_t dec_synaptics(struct decoder *d, struct ptr_report *r) {
  const uint8_t *b = d->buf;
  struct touch_sample s;
  uint8_t w = (uint8_t)(((b[0] & 0x30) >> 2) | ((b[0] & 0x04) >> 1) |
                        ((b[3] & 0x04) >> 2));
  uint8_t pad = (uint8_t)((b[0] & 1) | (b[0] & 2) |
                          (((b[0] ^ b[3]) & 1) ? BTN_MIDDLE : 0));
  if (d->tp && !d->tp->has_w)
    w = 4;
  if (w == 3) {
    /* A PS/2 packet of the stick in bytes 2, 5 and 6. */
    ps2_basic(b[1], b[4], b[5], r);
    r->buttons |= pad;
    return 1;
  }
  s.x = (uint16_t)(((b[3] & 0x10) << 8) | ((b[1] & 0x0f) << 8) | b[4]);
  /* The pad gives +y up; the engine needs +y down. */
  s.y = (uint16_t)(0x1fff - ((((b[3] & 0x20) << 7) | ((b[1] & 0xf0) << 4) |
                              b[5])));
  s.z = b[2];
  s.fingers = w == 0 ? 2 : w == 1 ? 3 : 1;
  s.buttons = pad;
  return to_touchpad(d, &s, r);
}

/* ALPS: a 6-byte absolute packet starts 11111xxx; a 3-byte PS/2 packet
 * from the stick starts xx00 1xxx. */
static uint8_t len_alps(uint8_t first) {
  if ((first & 0xf8) == 0xf8)
    return 6;
  if ((first & 0xc8) == 0x08)
    return 3;
  return 0;
}

/* ALPS protocol version 2. Z 127 marks relative motion of the stick in
 * X and Y. The pad reports a tap that it found itself as the gesture
 * bit with no finger bit; this gives it a pressure, so the engine sees a
 * short touch. */
static uint8_t dec_alps(struct decoder *d, struct ptr_report *r) {
  const uint8_t *b = d->buf;
  struct touch_sample s;
  uint16_t x, y;
  if (d->len == 3) {
    ps2_basic(b[0], b[1], b[2], r);
    return 1;
  }
  x = (uint16_t)(b[1] | ((b[2] & 0x78) << 4));
  y = (uint16_t)(b[4] | ((b[3] & 0x70) << 3));
  s.buttons = (uint8_t)((b[3] & 1 ? BTN_LEFT : 0) | (b[3] & 2 ? BTN_RIGHT : 0) |
                        (b[3] & 4 ? BTN_MIDDLE : 0));
  if (b[5] == 127) {
    r->dx = (int16_t)(x > 383 ? (int16_t)x - 768 : (int16_t)x);
    r->dy = (int16_t)-(y > 255 ? (int16_t)y - 512 : (int16_t)y);
    r->dz = r->dw = 0;
    r->buttons = s.buttons;
    return 1;
  }
  s.x = x;
  s.y = y;
  s.z = b[5];
  if ((b[2] & 1) && !(b[2] & 2))
    s.z = 40;
  s.fingers = 1;
  return to_touchpad(d, &s, r);
}

/* ---- Protocol tables -------------------------------------------------- */

#define MS_SYNC {0x40, 0x40, 0x40}, {0x40, 0, 0}
const struct proto proto_ms = {
  "Microsoft", 0, 3, MS_SYNC, 0, dec_ms, 0};
const struct proto proto_ms3 = {
  "Microsoft 3-button", CAP_MIDDLE, 3, MS_SYNC, 0, dec_ms3, 0};
const struct proto proto_logitech = {
  "Logitech", CAP_MIDDLE, 3, MS_SYNC, 0, dec_ms, ext_logitech};
const struct proto proto_mswheel = {
  "Microsoft wheel", CAP_MIDDLE | CAP_WHEEL, 3, MS_SYNC, 0, dec_ms,
  ext_mswheel};
const struct proto proto_msys = {
  "Mouse Systems", CAP_MIDDLE, 5, {0xf8}, {0x80}, 0, dec_msys, 0};
const struct proto proto_sun = {
  "Sun", CAP_MIDDLE, 3, {0xf8}, {0x80}, 0, dec_sun, 0};
const struct proto proto_mm = {
  "MM Series", CAP_MIDDLE, 3, {0xe0, 0x80, 0x80}, {0x80, 0, 0}, 0, dec_mm,
  0};
const struct proto proto_ps2 = {
  "PS/2", CAP_MIDDLE, 3, {0x08}, {0x08}, 0, dec_ps2, 0};
const struct proto proto_imps2 = {
  "IntelliMouse", CAP_MIDDLE | CAP_WHEEL, 4, {0x08}, {0x08}, 0, dec_imps2,
  0};
const struct proto proto_imex = {
  "IntelliMouse Explorer", CAP_MIDDLE | CAP_WHEEL, 4, {0x08}, {0x08}, 0,
  dec_imex, 0};
const struct proto proto_synaptics = {
  "Synaptics touchpad", CAP_MIDDLE | CAP_WHEEL, 6, {0xc8, 0, 0, 0xc8},
  {0x80, 0, 0, 0xc0}, len_synaptics, dec_synaptics, 0};
const struct proto proto_alps = {
  "ALPS touchpad", CAP_MIDDLE | CAP_WHEEL, 6,
  {0xf8, 0x80, 0x80, 0x80, 0x80, 0x80}, {0xf8, 0, 0, 0, 0, 0}, len_alps,
  dec_alps, 0};

/* ---- The framer ------------------------------------------------------- */

void decoder_init(struct decoder *d, const struct proto *proto,
                  struct touchpad *tp) {
  d->proto = proto;
  d->tp = tp;
  d->pos = 0;
  d->len = 0;
  d->extra_ok = 0;
  d->buttons = 0;
  d->dropped = 0;
  d->last_tick = 0;
}

uint8_t decoder_feed(struct decoder *d, uint8_t byte, struct ptr_report *r) {
  const struct proto *p = d->proto;
  if (d->pos > 0 && d->len == p->size &&
      (byte & p->mask[d->pos]) != p->value[d->pos]) {
    /* The packet is bad: start again, maybe with this byte. */
    d->dropped += d->pos;
    d->pos = 0;
  }
  if (d->pos == 0) {
    uint8_t len = p->length ? p->length(byte)
                  : (byte & p->mask[0]) == p->value[0] ? p->size : 0;
    if (!len) {
      if (d->extra_ok && p->extra) {
        d->extra_ok = 0;
        return p->extra(d, byte, r);
      }
      d->dropped++;
      return 0;
    }
    d->extra_ok = 0;
    d->len = len;
  }
  d->buf[d->pos++] = byte;
  if (d->pos < d->len)
    return 0;
  d->pos = 0;
  d->extra_ok = 1;
  return p->decode(d, r);
}

void decoder_gap(struct decoder *d, uint16_t tick) {
  if (d->pos && (uint16_t)(tick - d->last_tick) > 1) {
    d->dropped += d->pos;
    d->pos = 0;
  }
  d->last_tick = tick;
}

/* ---- Bus mice ---------------------------------------------------------- */

void decode_logibus(const uint8_t nib[4], struct ptr_report *r) {
  uint8_t n = (uint8_t)~nib[3];
  r->dx = (int8_t)(((nib[1] & 0x0f) << 4) | (nib[0] & 0x0f));
  r->dy = (int8_t)(((nib[3] & 0x0f) << 4) | (nib[2] & 0x0f));
  r->dz = r->dw = 0;
  r->buttons = (uint8_t)(((n & 0x80) ? BTN_LEFT : 0) |
                         ((n & 0x40) ? BTN_MIDDLE : 0) |
                         ((n & 0x20) ? BTN_RIGHT : 0));
}

void decode_inport(uint8_t btn, uint8_t x, uint8_t y, struct ptr_report *r) {
  r->dx = (int8_t)x;
  r->dy = (int8_t)y;
  r->dz = r->dw = 0;
  r->buttons = (uint8_t)(((btn & 4) ? BTN_LEFT : 0) | ((btn & 2) ? BTN_RIGHT : 0) |
                         ((btn & 1) ? BTN_MIDDLE : 0));
}
