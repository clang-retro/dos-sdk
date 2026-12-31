/*
 * The pointer state of the INT 33h interface. Refer to pointer.h.
 */
#include "pointer.h"

/* Returns V inside A..B. */
static int16_t clamp(int32_t v, int16_t a, int16_t b) {
  return v < a ? a : v > b ? b : (int16_t)v;
}

void pointer_reset(struct pointer *p) {
  unsigned i;
  p->x = (int16_t)((p->xmin + p->xmax + 1) / 2);
  p->y = (int16_t)((p->ymin + p->ymax + 1) / 2);
  p->mickx = p->micky = 0;
  p->hmickx = p->hmicky = 0;
  p->accx = p->accy = 0;
  p->mpp_x = 8;
  p->mpp_y = 16;
  p->sens_x = p->sens_y = p->sens_ds = 50;
  p->ds_threshold = 64;
  p->speed = 0;
  p->tick_mickeys = 0;
  p->wheel = 0;
  for (i = 0; i < NBUTTONS; i++) {
    p->press[i].count = p->release[i].count = 0;
    p->press[i].x = p->release[i].x = 0;
    p->press[i].y = p->release[i].y = 0;
  }
  p->wheel_stat.count = 0;
  p->wheel_stat.x = p->wheel_stat.y = 0;
}

void pointer_xrange(struct pointer *p, int16_t a, int16_t b) {
  p->xmin = a < b ? a : b;
  p->xmax = a < b ? b : a;
  p->x = clamp(p->x, p->xmin, p->xmax);
}

void pointer_yrange(struct pointer *p, int16_t a, int16_t b) {
  p->ymin = a < b ? a : b;
  p->ymax = a < b ? b : a;
  p->y = clamp(p->y, p->ymin, p->ymax);
}

void pointer_set(struct pointer *p, int16_t x, int16_t y) {
  p->x = clamp(x, p->xmin, p->xmax);
  p->y = clamp(y, p->ymin, p->ymax);
  p->accx = p->accy = 0;
}

int16_t pointer_x(const struct pointer *p) {
  return (int16_t)(p->x & ~(int16_t)(p->xgran - 1));
}

int16_t pointer_y(const struct pointer *p) {
  return (int16_t)(p->y & ~(int16_t)(p->ygran - 1));
}

/* Changes D mickeys to pixels. ACC keeps the part of a pixel that is
 * left; SENS is the speed (50 is normal) and MPP the mickeys for 8
 * pixels. FAST doubles the motion. */
static int32_t to_pixels(int16_t d, int32_t *acc, uint16_t sens, uint16_t mpp,
                         uint8_t fast) {
  int32_t div = (int32_t)mpp * 50;
  int32_t q;
  *acc += (int32_t)d * 8 * sens * (fast ? 2 : 1);
  q = *acc / div;
  *acc -= q * div;
  return q;
}

/* Counts one event in S at the reported position. */
static void count(struct pointer *p, struct btn_stat *s) {
  s->count++;
  s->x = pointer_x(p);
  s->y = pointer_y(p);
}

uint8_t pointer_report(struct pointer *p, const struct ptr_report *r) {
  /* The event bits for a press and a release of left, right, middle. */
  static const uint8_t ev_dn[3] = {EV_LEFT_DN, EV_RIGHT_DN, EV_MID_DN};
  static const uint8_t ev_up[3] = {EV_LEFT_UP, EV_RIGHT_UP, EV_MID_UP};
  uint8_t ev = 0, changed, i;
  if (r->dx || r->dy) {
    /* The double-speed sensitivity scales the measured speed. */
    uint8_t fast = (uint32_t)p->speed * p->sens_ds / 50 > p->ds_threshold;
    uint16_t m = (uint16_t)((r->dx < 0 ? -r->dx : r->dx) +
                            (r->dy < 0 ? -r->dy : r->dy));
    p->mickx = (int16_t)(p->mickx + r->dx);
    p->micky = (int16_t)(p->micky + r->dy);
    p->hmickx = (int16_t)(p->hmickx + r->dx);
    p->hmicky = (int16_t)(p->hmicky + r->dy);
    p->tick_mickeys = (uint16_t)(p->tick_mickeys + m < p->tick_mickeys
                                     ? 0xffff : p->tick_mickeys + m);
    p->x = clamp(p->x + to_pixels(r->dx, &p->accx, p->sens_x, p->mpp_x, fast),
                 p->xmin, p->xmax);
    p->y = clamp(p->y + to_pixels(r->dy, &p->accy, p->sens_y, p->mpp_y, fast),
                 p->ymin, p->ymax);
    ev |= EV_MOVE;
  }
  changed = (uint8_t)(r->buttons ^ p->buttons);
  p->buttons = r->buttons;
  for (i = 0; i < NBUTTONS; i++) {
    uint8_t bit = (uint8_t)(1 << i);
    if (!(changed & bit))
      continue;
    if (r->buttons & bit) {
      count(p, &p->press[i]);
      if (i < 3)
        ev |= ev_dn[i];
    } else {
      count(p, &p->release[i]);
      if (i < 3)
        ev |= ev_up[i];
    }
  }
  if (r->dz) {
    p->wheel = (int16_t)(p->wheel + r->dz);
    p->wheel_stat.x = pointer_x(p);
    p->wheel_stat.y = pointer_y(p);
    ev |= EV_WHEEL;
  }
  return ev;
}

void pointer_tick(struct pointer *p) {
  /* 18.2 ticks each second; 18 is near enough for a threshold. */
  uint32_t s = (uint32_t)p->tick_mickeys * 18;
  p->speed = s > 0xffff ? 0xffff : (uint16_t)s;
  p->tick_mickeys = 0;
}
