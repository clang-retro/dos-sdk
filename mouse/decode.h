/*
 * Packet decoders for mouse and touchpad protocols. This code does not
 * touch hardware, so the host tests compile it too (tests/mouse).
 *
 * A decoder gets the bytes that the device sends, one at a time, finds
 * the start of each packet and makes a struct ptr_report from it. Each
 * protocol is a struct proto: a table of sync patterns and a decode
 * function. Protocols with an absolute position (touchpads) give a
 * struct touch_sample to the gesture engine in touchpad.h.
 */
#ifndef MOUSE_DECODE_H
#define MOUSE_DECODE_H

#include <stdint.h>

/* Button bits, in the order of INT 33h function 03h. */
#define BTN_LEFT   0x01
#define BTN_RIGHT  0x02
#define BTN_MIDDLE 0x04
#define BTN_4      0x08
#define BTN_5      0x10

/* One report of relative motion.
 * dx, dy: mickeys; +x is right, +y is down.
 * dz: vertical wheel steps; + is toward the user (scroll down).
 * dw: horizontal wheel steps; + is right.
 * buttons: BTN_* bits that are down now. */
struct ptr_report {
  int16_t dx, dy;
  int8_t dz, dw;
  uint8_t buttons;
};

struct decoder;
struct touchpad;

/* What a protocol can report (struct proto.caps). */
#define CAP_MIDDLE 0x01
#define CAP_WHEEL  0x02

/* One protocol. The decoder collects SIZE bytes (or the length that
 * LENGTH gives for the first byte) and calls DECODE. Byte I of a packet
 * must match (byte & mask[I]) == value[I]; a byte that does not match
 * starts a new packet, or is dropped.
 *
 * EXTRA, if set, gets a byte that comes after a full packet and does not
 * start a new one (the fourth byte of Logitech and wheel serial mice).
 * DECODE and EXTRA return 1 when they filled the report. */
struct proto {
  const char *name;
  uint8_t caps;          /* CAP_* */
  uint8_t size;
  uint8_t mask[6];
  uint8_t value[6];
  uint8_t (*length)(uint8_t first);
  uint8_t (*decode)(struct decoder *d, struct ptr_report *r);
  uint8_t (*extra)(struct decoder *d, uint8_t byte, struct ptr_report *r);
};

/* The state of one decoder. */
struct decoder {
  const struct proto *proto;
  struct touchpad *tp;   /* gesture engine, for touchpad protocols */
  uint8_t buf[8];
  uint8_t pos;           /* bytes in buf */
  uint8_t len;           /* length of the packet in buf */
  uint8_t extra_ok;      /* a full packet ended; an extra byte can come */
  uint8_t buttons;       /* buttons from the last packet */
  uint16_t dropped;      /* bytes dropped to find the packet start */
  uint16_t last_tick;    /* timer tick of the last byte */
};

/* Serial protocols (1200 baud). */
extern const struct proto proto_ms;        /* Microsoft, 2 buttons */
extern const struct proto proto_ms3;       /* Microsoft, middle by a null packet */
extern const struct proto proto_logitech;  /* Logitech MouseMan, 3 buttons */
extern const struct proto proto_mswheel;   /* Microsoft IntelliMouse serial */
extern const struct proto proto_msys;      /* Mouse Systems, 5 bytes */
extern const struct proto proto_sun;       /* Mouse Systems, 3 bytes (Sun) */
extern const struct proto proto_mm;        /* MM Series */
/* PS/2 protocols. */
extern const struct proto proto_ps2;       /* standard, 3 bytes */
extern const struct proto proto_imps2;     /* IntelliMouse, wheel */
extern const struct proto proto_imex;      /* IntelliMouse Explorer, 5 buttons */
extern const struct proto proto_synaptics; /* Synaptics touchpad, absolute */
extern const struct proto proto_alps;      /* ALPS touchpad v2, absolute */

/* Starts DECODER with PROTO. TP is the gesture engine for a touchpad
 * protocol, or NULL. */
void decoder_init(struct decoder *d, const struct proto *proto,
                  struct touchpad *tp);

/* Gives one byte to the decoder. Returns 1 when the byte completed a
 * report in R, else 0. */
uint8_t decoder_feed(struct decoder *d, uint8_t byte, struct ptr_report *r);

/* Tells the decoder the timer tick (18.2 each second) of the next byte.
 * A mouse sends the bytes of a packet with no pause, so a packet that
 * stopped for more than one tick lost a byte: the decoder drops it and
 * waits for the start of a new packet. */
void decoder_gap(struct decoder *d, uint16_t tick);

/* Decodes the four nibble reads of a Logitech bus mouse (X low, X high,
 * Y low, Y high with buttons) into R. */
void decode_logibus(const uint8_t nib[4], struct ptr_report *r);

/* Decodes the button, X and Y registers of a Microsoft InPort bus mouse
 * into R. */
void decode_inport(uint8_t btn, uint8_t x, uint8_t y, struct ptr_report *r);

#endif
