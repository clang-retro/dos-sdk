/*
 * The gesture engine for touchpads in absolute mode. It changes finger
 * positions into relative motion, buttons and wheel steps:
 *
 * - One finger moves the pointer.
 * - A short tap clicks the left button. Two fingers click the right
 *   button. Three fingers click the middle button.
 * - A tap and then a touch in a short time holds the left button down
 *   while the finger moves (tap and drag).
 * - A finger that starts at the right edge scrolls the wheel (edge
 *   scroll). Two fingers that move scroll the wheel too.
 *
 * The engine counts time in packets and in timer ticks (18.2 each
 * second). This code does not touch hardware.
 */
#ifndef MOUSE_TOUCHPAD_H
#define MOUSE_TOUCHPAD_H

#include "decode.h"

/* Gesture modes (struct touchpad.mode). */
#define TPM_MOVE   0
#define TPM_SCROLL 1

/* Features (struct touchpad.flags). */
#define TP_TAP          0x01
#define TP_EDGE_SCROLL  0x02
#define TP_TWO_SCROLL   0x04
#define TP_ALL          0x07

/* One sample from the pad. x and y are pad units with y down. z is the
 * pressure (0 means no finger). fingers is 1, 2 or 3 (0 when unknown).
 * buttons are the physical buttons (BTN_* bits). */
struct touch_sample {
  uint16_t x, y;
  uint8_t z;
  uint8_t fingers;
  uint8_t buttons;
};

/* The pad: its geometry, the settings and the gesture state. */
struct touchpad {
  /* Geometry and settings. touchpad_init sets them. */
  uint16_t xmin, xmax, ymin, ymax;
  uint8_t z_touch;      /* pressure that starts a touch */
  uint8_t z_release;    /* pressure that ends it */
  uint8_t num, den;     /* mickeys = units * num / den */
  uint16_t scroll_step; /* pad units for one wheel step */
  uint16_t tap_travel;  /* most pad units a tap can move */
  uint8_t flags;        /* TP_* */
  uint8_t has_w;        /* the pad gives the finger count (Synaptics W) */

  /* Gesture state. */
  uint8_t touching;     /* a finger is on the pad */
  uint8_t mode;         /* TPM_* */
  uint8_t fingers_max;  /* most fingers in this touch */
  uint16_t lastx, lasty;
  int16_t remx, remy;   /* remainders of the scaling */
  int16_t scroll_acc;   /* pad units toward the next wheel step */
  uint16_t packets;     /* packets in this touch */
  uint16_t travel;      /* pad units moved in this touch */
  uint8_t tap_buttons;  /* buttons that a tap holds down now */
  uint8_t tap_ticks;    /* ticks until the tap releases */
  uint8_t dragging;     /* the touch holds the tap button (drag) */
  uint8_t tap_again;    /* click again at the next tick (double tap) */
  uint8_t last_fingers; /* fingers in the last sample */
  uint8_t last_out;     /* buttons in the last report */
  uint8_t phys;         /* physical buttons that are down now */
  uint8_t phys_down;    /* a physical button went down in this touch */
};

/* Sets the geometry of the pad and the default settings. The
 * scaling NUM/DEN gives mickeys from pad units. */
void touchpad_init(struct touchpad *tp, uint16_t xmin, uint16_t xmax,
                   uint16_t ymin, uint16_t ymax, uint8_t num, uint8_t den);

/* Processes one sample. Returns 1 when R has a report (motion, wheel or
 * a change of buttons), else 0. */
uint8_t touchpad_update(struct touchpad *tp, const struct touch_sample *s,
                        struct ptr_report *r);

/* Counts one timer tick. Returns 1 when R has a report: a tap released
 * its button. */
uint8_t touchpad_tick(struct touchpad *tp, struct ptr_report *r);

#endif
