/*
 * The gesture engine for touchpads in absolute mode. Refer to
 * touchpad.h for the gestures.
 */
#include "touchpad.h"

/* A touch of this many packets or fewer can be a tap. Pads send 80 to
 * 100 packets each second, so this is about 0.2 seconds. */
#define TAP_PACKETS 20
/* Ticks that a tap holds its button down (about 0.16 seconds). A new
 * touch in this time starts a drag. */
#define TAP_TICKS 3

void touchpad_init(struct touchpad *tp, uint16_t xmin, uint16_t xmax,
                   uint16_t ymin, uint16_t ymax, uint8_t num, uint8_t den) {
  uint8_t *p = (uint8_t *)tp;
  unsigned i;
  for (i = 0; i < sizeof *tp; i++)
    p[i] = 0;
  tp->xmin = xmin;
  tp->xmax = xmax;
  tp->ymin = ymin;
  tp->ymax = ymax;
  tp->num = num;
  tp->den = den;
  tp->z_touch = 30;
  tp->z_release = 25;
  tp->scroll_step = (uint16_t)((ymax - ymin) / 20);
  tp->tap_travel = (uint16_t)((xmax - xmin) / 40);
  tp->flags = TP_ALL;
  tp->has_w = 1;
}

/* Scales pad units D to mickeys. REM keeps the remainder for the next
 * call, so slow motion is not lost. */
static int16_t scale(const struct touchpad *tp, int16_t d, int16_t *rem) {
  int32_t v = (int32_t)d * tp->num + *rem;
  int16_t q = (int16_t)(v / tp->den);
  *rem = (int16_t)(v - (int32_t)q * tp->den);
  return q;
}

/* Returns |V|, limited to the range of uint16_t additions below. */
static uint16_t mag(int16_t v) {
  return (uint16_t)(v < 0 ? -v : v);
}

/* Starts a touch at sample S. */
static void touch_start(struct touchpad *tp, const struct touch_sample *s) {
  uint16_t edge = (uint16_t)(tp->xmax - (tp->xmax - tp->xmin) / 12);
  tp->touching = 1;
  tp->packets = 0;
  tp->travel = 0;
  tp->fingers_max = s->fingers;
  tp->last_fingers = s->fingers;
  tp->lastx = s->x;
  tp->lasty = s->y;
  tp->remx = tp->remy = 0;
  tp->scroll_acc = 0;
  tp->mode = ((tp->flags & TP_EDGE_SCROLL) && s->x >= edge) ? TPM_SCROLL
                                                           : TPM_MOVE;
  /* A touch soon after a tap drags with the tap button down. */
  if (tp->tap_buttons == BTN_LEFT && tp->tap_ticks) {
    tp->dragging = 1;
    tp->tap_ticks = 0;
  }
}

/* Ends a touch. A short touch that did not move is a tap: it presses a
 * button that touchpad_tick releases. */
static void touch_end(struct touchpad *tp) {
  uint8_t tap = (tp->flags & TP_TAP) && tp->packets <= TAP_PACKETS &&
                tp->travel <= tp->tap_travel && !tp->phys_down;
  tp->touching = 0;
  if (tp->dragging) {
    tp->dragging = 0;
    tp->tap_buttons = 0;
    /* A short second touch was the second tap of a double tap. */
    tp->tap_again = tap;
    return;
  }
  if (tap) {
    tp->tap_buttons = tp->fingers_max >= 3 ? BTN_MIDDLE
                      : tp->fingers_max == 2 ? BTN_RIGHT : BTN_LEFT;
    tp->tap_ticks = TAP_TICKS;
  }
}

/* Moves the finger to sample S: the pointer moves, or the wheel turns
 * in scroll mode. */
static void touch_move(struct touchpad *tp, const struct touch_sample *s,
                       struct ptr_report *r) {
  int16_t dx = (int16_t)(s->x - tp->lastx);
  int16_t dy = (int16_t)(s->y - tp->lasty);
  tp->lastx = s->x;
  tp->lasty = s->y;
  if (tp->packets < 0xffff)
    tp->packets++;
  if (s->fingers > tp->fingers_max)
    tp->fingers_max = s->fingers;
  if (s->fingers != tp->last_fingers) {
    /* The pad gives the middle of the fingers, which jumps when a
     * finger comes or goes. */
    tp->last_fingers = s->fingers;
    return;
  }
  if ((uint32_t)tp->travel + mag(dx) + mag(dy) < 0xffff)
    tp->travel = (uint16_t)(tp->travel + mag(dx) + mag(dy));
  else
    tp->travel = 0xffff;
  if (s->fingers >= 2 && (tp->flags & TP_TWO_SCROLL))
    tp->mode = TPM_SCROLL;
  if (tp->mode == TPM_MOVE) {
    r->dx = scale(tp, dx, &tp->remx);
    r->dy = scale(tp, dy, &tp->remy);
    return;
  }
  tp->scroll_acc = (int16_t)(tp->scroll_acc + dy);
  while (tp->scroll_acc >= (int16_t)tp->scroll_step) {
    r->dz++;
    tp->scroll_acc = (int16_t)(tp->scroll_acc - tp->scroll_step);
  }
  while (tp->scroll_acc <= -(int16_t)tp->scroll_step) {
    r->dz--;
    tp->scroll_acc = (int16_t)(tp->scroll_acc + tp->scroll_step);
  }
}

/* Fills the buttons of R. Returns 1 when they changed. */
static uint8_t out_buttons(struct touchpad *tp, struct ptr_report *r) {
  uint8_t b = (uint8_t)(tp->phys | tp->tap_buttons);
  uint8_t changed = b != tp->last_out;
  tp->last_out = b;
  r->buttons = b;
  return changed;
}

uint8_t touchpad_update(struct touchpad *tp, const struct touch_sample *s,
                        struct ptr_report *r) {
  r->dx = r->dy = 0;
  r->dz = r->dw = 0;
  tp->phys = s->buttons;
  if (s->buttons)
    tp->phys_down = 1;
  if (!tp->touching) {
    if (s->z >= tp->z_touch) {
      tp->phys_down = s->buttons != 0;
      touch_start(tp, s);
    }
  } else if (s->z < tp->z_release) {
    touch_end(tp);
  } else {
    touch_move(tp, s, r);
  }
  return (uint8_t)(out_buttons(tp, r) | (r->dx != 0) | (r->dy != 0) |
                   (r->dz != 0));
}

uint8_t touchpad_tick(struct touchpad *tp, struct ptr_report *r) {
  r->dx = r->dy = 0;
  r->dz = r->dw = 0;
  if (tp->tap_again) {
    tp->tap_again = 0;
    tp->tap_buttons = BTN_LEFT;
    tp->tap_ticks = TAP_TICKS;
  } else if (tp->tap_ticks && !tp->dragging && --tp->tap_ticks == 0) {
    tp->tap_buttons = 0;
  }
  return out_buttons(tp, r);
}
