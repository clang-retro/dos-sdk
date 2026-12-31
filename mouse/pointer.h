/*
 * The pointer state of the INT 33h interface: the position in virtual
 * screen pixels, the limits, the mickey counters, the button counters
 * and the wheel. pointer_report changes the state for one report of
 * motion and gives the INT 33h event bits. This code does not touch
 * hardware.
 */
#ifndef MOUSE_POINTER_H
#define MOUSE_POINTER_H

#include "decode.h"

/* INT 33h event bits (function 0Ch call mask). */
#define EV_MOVE      0x01
#define EV_LEFT_DN   0x02
#define EV_LEFT_UP   0x04
#define EV_RIGHT_DN  0x08
#define EV_RIGHT_UP  0x10
#define EV_MID_DN    0x20
#define EV_MID_UP    0x40
#define EV_WHEEL     0x80

/* Buttons that have press and release counters (left, right, middle,
 * 4 and 5). */
#define NBUTTONS 5

/* A count and the position of the last event (INT 33h functions 05h and
 * 06h). */
struct btn_stat {
  uint16_t count;
  int16_t x, y;
};

struct pointer {
  int16_t x, y;                 /* position */
  int16_t xmin, xmax, ymin, ymax;
  uint16_t xgran, ygran;        /* reported X and Y are multiples */
  int16_t mickx, micky;         /* mickey counters (function 0Bh) */
  int16_t hmickx, hmicky;       /* mickey counters for the event handler */
  int32_t accx, accy;           /* motion not given to the position yet */
  uint16_t mpp_x, mpp_y;        /* mickeys for 8 pixels (function 0Fh) */
  uint16_t sens_x, sens_y;      /* speed, 1 to 100; 50 is normal */
  uint16_t sens_ds;             /* double-speed threshold sensitivity */
  uint16_t ds_threshold;        /* mickeys each second (function 13h) */
  uint16_t speed;               /* mickeys each second, last tick */
  uint16_t tick_mickeys;        /* mickeys since the last tick */
  uint8_t buttons;              /* BTN_* that are down */
  int16_t wheel;                /* wheel steps not read yet */
  struct btn_stat press[NBUTTONS], release[NBUTTONS];
  struct btn_stat wheel_stat;   /* wheel steps and the last position */
};

/* Sets the defaults of function 00h, with the position in the middle of
 * the limits that are set. Keeps the limits and the granularity. */
void pointer_reset(struct pointer *p);

/* Sets the limits of X or Y (functions 07h and 08h) and puts the
 * position inside them. */
void pointer_xrange(struct pointer *p, int16_t a, int16_t b);
void pointer_yrange(struct pointer *p, int16_t a, int16_t b);

/* Moves the position to X, Y inside the limits (function 04h). */
void pointer_set(struct pointer *p, int16_t x, int16_t y);

/* The reported position: the position as a multiple of the granularity. */
int16_t pointer_x(const struct pointer *p);
int16_t pointer_y(const struct pointer *p);

/* Applies one report R. Returns the EV_* bits of what changed. */
uint8_t pointer_report(struct pointer *p, const struct ptr_report *r);

/* Counts one timer tick (18.2 each second): measures the speed for the
 * double-speed threshold. */
void pointer_tick(struct pointer *p);

#endif
