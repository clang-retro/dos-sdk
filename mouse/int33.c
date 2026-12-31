/*
 * The INT 33h interface: the Microsoft mouse functions, the wheel
 * extension (function 11h) and the event handlers.
 */
#include "driver.h"

struct device dev;
struct decoder dec;
struct touchpad pad;
struct pointer ptr;
char drv_stack[DRV_STACK_SIZE];
uint16_t frame_ss, frame_sp;
vector old_timer, old_video, old_int33;

static uint8_t enabled = 1;  /* functions 1Fh and 20h */
static uint8_t wheel_api;    /* the program called function 11h */

/* The event handlers: the main one (functions 0Ch and 14h) and three
 * alternate ones (function 18h), each with its call mask and the events
 * that it did not get yet. */
struct handler {
  void __far *fn;
  uint16_t mask;
  uint8_t pending;
};
#define NALT 3
static struct handler main_h, alt_h[NALT];
static int8_t pending_wheel;  /* wheel steps for the next handler call */

/* The registers and the address of the next handler call (entry.S). */
uint16_t uc_ax, uc_bx, uc_cx, uc_dx, uc_si, uc_di;
void __far *uc_fn;

static const char copyright[] =
    "Copyright 2026 clang-retro. Apache-2.0 WITH LLVM-exception";
/* Function 6Dh: the version bytes, then a name. */
static const char version_str[] = {DRV_VERSION_MAJOR, DRV_VERSION_MINOR,
                                   'c', 'l', 'a', 'n', 'g', '-', 'r', 'e',
                                   't', 'r', 'o', 0};

/* Returns the BIOS shift state as the alternate handler bits: shift 20h,
 * Ctrl 40h, Alt 80h. */
static uint8_t shift_bits(void) {
  uint8_t s = *(uint8_t __far *)MK_FP(0x40, 0x17);
  return (uint8_t)(((s & 3) ? 0x20 : 0) | ((s & 4) ? 0x40 : 0) |
                   ((s & 8) ? 0x80 : 0));
}

/* Returns the buttons for functions 03h, 05h and 06h and the handlers:
 * buttons 4 and 5 (bits 3 and 4) only after function 11h, as older
 * programs can compare BX with the three-button values. */
static uint16_t report_buttons(void) {
  return wheel_api ? ptr.buttons : (uint16_t)(ptr.buttons & 7);
}

/* Gives events EV to the handlers whose masks have them. */
static void queue(uint8_t ev) {
  unsigned i;
  if (!ev)
    return;
  if (main_h.fn)
    main_h.pending |= (uint8_t)(ev & main_h.mask);
  if (ev & 0x1f) {
    uint8_t sh = shift_bits();
    for (i = 0; i < NALT; i++)
      if (alt_h[i].fn && (alt_h[i].mask & 0xe0) == sh)
        alt_h[i].pending |= (uint8_t)(ev & alt_h[i].mask & 0x1f);
  }
}

void deliver(const struct ptr_report *r) {
  uint8_t ev;
  if (!enabled)
    return;
  ev = pointer_report(&ptr, r);
  if (ev & EV_MOVE)
    cursor_moved();
  if (ev & EV_WHEEL) {
    int16_t w = (int16_t)(pending_wheel + r->dz);
    pending_wheel = (int8_t)(w > 127 ? 127 : w < -128 ? -128 : w);
  }
  if (!wheel_api)
    ev &= (uint8_t)~EV_WHEEL;
  queue(ev);
}

/* Chooses the next handler call. Returns 1 and sets uc_* when a handler
 * must be called (entry.S then calls it). */
uint16_t user_prepare(void) {
  struct handler *h = 0;
  unsigned i;
  if (main_h.pending)
    h = &main_h;
  for (i = 0; !h && i < NALT; i++)
    if (alt_h[i].pending)
      h = &alt_h[i];
  if (!h)
    return 0;
  uc_ax = h->pending;
  uc_bx = report_buttons();
  if ((h->pending & EV_WHEEL) && wheel_api) {
    uc_bx |= (uint16_t)((uint8_t)pending_wheel << 8);
    pending_wheel = 0;
  }
  uc_cx = (uint16_t)pointer_x(&ptr);
  uc_dx = (uint16_t)pointer_y(&ptr);
  uc_si = (uint16_t)ptr.hmickx;
  uc_di = (uint16_t)ptr.hmicky;
  uc_fn = h->fn;
  h->pending = 0;
  return 1;
}

/* The mouse IRQ (entry.S). */
void irq_service(void) {
  dev.service();
}

/* IRQ 0, after the BIOS handler (entry.S). */
void timer_tick(void) {
  struct ptr_report r;
  pointer_tick(&ptr);
  if (dec.tp && touchpad_tick(dec.tp, &r))
    deliver(&r);
}

/* Returns the number of buttons for functions 00h and 21h. */
static uint16_t button_count(void) {
  return (dec.proto->caps & CAP_MIDDLE) ? 3 : 2;
}

/* Sets the state of function 00h: defaults for the current video mode. */
void driver_reset(void) {
  unsigned i;
  video_detect();
  cursor_reset();
  /* Text modes report the cell grid; 320-pixel modes report even X. */
  ptr.xgran = (uint16_t)(1u << video_xshift());
  ptr.ygran = (uint16_t)(1u << video_yshift());
  pointer_xrange(&ptr, 0, (int16_t)video_maxx());
  pointer_yrange(&ptr, 0, (int16_t)video_maxy());
  pointer_reset(&ptr);
  main_h.fn = 0;
  main_h.mask = 0;
  main_h.pending = 0;
  for (i = 0; i < NALT; i++)
    alt_h[i].pending = 0;
  pending_wheel = 0;
  wheel_api = 0;
}

/* Copies N bytes from S to D (far). */
static void fcopy(void __far *d, const void __far *s, uint16_t n) {
  uint8_t __far *dp = d;
  const uint8_t __far *sp = s;
  while (n--)
    *dp++ = *sp++;
}

/* The state that functions 16h and 17h save and restore. */
struct saved_state {
  struct pointer ptr;
  struct handler main_h;
  uint8_t wheel_api;
};

/* Fills the frame for functions 05h and 06h from the counter S, and
 * clears the counter. */
static void button_info(struct frame __far *f, struct btn_stat *s) {
  f->bx = s->count;
  f->cx = (uint16_t)s->x;
  f->dx = (uint16_t)s->y;
  s->count = 0;
}

/* Answers the INT 33h call in the current frame (entry.S). */
void int33_dispatch(void) {
  struct frame __far *f = cur_frame();
  uint16_t fn = f->ax;
  switch (fn) {
  case 0x00:  /* reset and status */
  case 0x21:  /* software reset */
    driver_reset();
    f->ax = 0xffff;
    f->bx = button_count();
    break;
  case 0x01:
    cursor_show();
    break;
  case 0x02:
    cursor_hide();
    break;
  case 0x03:  /* position and buttons; BH = wheel after function 11h */
    f->bx = report_buttons();
    if (wheel_api) {
      f->bx |= (uint16_t)((uint8_t)(int8_t)ptr.wheel << 8);
      ptr.wheel = 0;
    }
    f->cx = (uint16_t)pointer_x(&ptr);
    f->dx = (uint16_t)pointer_y(&ptr);
    break;
  case 0x04:
    pointer_set(&ptr, (int16_t)f->cx, (int16_t)f->dx);
    cursor_moved();
    break;
  case 0x05:  /* press information; BX = FFFFh: the wheel */
  case 0x06:  /* release information */
    if (f->bx == 0xffff && wheel_api) {
      f->ax = report_buttons();
      f->bx = (uint16_t)ptr.wheel;
      f->cx = (uint16_t)ptr.wheel_stat.x;
      f->dx = (uint16_t)ptr.wheel_stat.y;
      ptr.wheel = 0;
    } else {
      uint16_t b = f->bx < NBUTTONS ? f->bx : 0;
      f->ax = report_buttons();
      button_info(f, fn == 5 ? &ptr.press[b] : &ptr.release[b]);
    }
    break;
  case 0x07:
    pointer_xrange(&ptr, (int16_t)f->cx, (int16_t)f->dx);
    cursor_moved();
    break;
  case 0x08:
    pointer_yrange(&ptr, (int16_t)f->cx, (int16_t)f->dx);
    cursor_moved();
    break;
  case 0x09:
    cursor_graphics((int16_t)f->bx, (int16_t)f->cx,
                    (const uint16_t __far *)MK_FP(f->es, f->dx));
    break;
  case 0x0a:
    cursor_text(f->bx, f->cx, f->dx);
    break;
  case 0x0b:  /* motion counters */
    f->cx = (uint16_t)ptr.mickx;
    f->dx = (uint16_t)ptr.micky;
    ptr.mickx = ptr.micky = 0;
    break;
  case 0x0c:  /* event handler */
    main_h.fn = MK_FP(f->es, f->dx);
    main_h.mask = f->cx;
    main_h.pending = 0;
    break;
  case 0x0f:  /* mickeys for 8 pixels */
    if (f->cx)
      ptr.mpp_x = f->cx;
    if (f->dx)
      ptr.mpp_y = f->dx;
    break;
  case 0x10:  /* exclusion area */
    cursor_exclude((int16_t)f->cx, (int16_t)f->dx, (int16_t)f->si,
                   (int16_t)f->di);
    break;
  case 0x11:  /* wheel API (CuteMouse 2.0): "WM", wheel present */
    wheel_api = 1;
    ptr.wheel = 0;
    f->ax = 0x574d;
    f->bx = 0;
    f->cx = (dec.proto->caps & CAP_WHEEL) ? 1 : 0;
    break;
  case 0x13:
    ptr.ds_threshold = f->dx ? f->dx : 64;
    break;
  case 0x14: {  /* swap event handlers */
    void __far *old = main_h.fn;
    uint16_t mask = main_h.mask;
    main_h.fn = MK_FP(f->es, f->dx);
    main_h.mask = f->cx;
    main_h.pending = 0;
    f->cx = mask;
    f->dx = FP_OFF(old);
    f->es = FP_SEG(old);
    break;
  }
  case 0x15:  /* size of the saved state */
    f->bx = sizeof(struct saved_state);
    break;
  case 0x16: {
    struct saved_state __far *s = MK_FP(f->es, f->dx);
    fcopy(&s->ptr, &ptr, sizeof ptr);
    fcopy(&s->main_h, &main_h, sizeof main_h);
    s->wheel_api = wheel_api;
    break;
  }
  case 0x17: {
    const struct saved_state __far *s = MK_FP(f->es, f->dx);
    fcopy(&ptr, &s->ptr, sizeof ptr);
    fcopy(&main_h, &s->main_h, sizeof main_h);
    main_h.pending = 0;
    wheel_api = s->wheel_api;
    cursor_moved();
    break;
  }
  case 0x18: {  /* alternate event handler */
    unsigned i, free = NALT;
    uint16_t m = f->cx;
    for (i = 0; i < NALT; i++) {
      if (alt_h[i].fn && (alt_h[i].mask & 0xe0) == (m & 0xe0))
        free = i;
      else if (!alt_h[i].fn && free == NALT)
        free = i;
    }
    if (!(m & 0xe0) || free == NALT) {
      f->ax = 0xffff;
      break;
    }
    alt_h[free].fn = (m & 0x1f) ? MK_FP(f->es, f->dx) : 0;
    alt_h[free].mask = m;
    alt_h[free].pending = 0;
    break;
  }
  case 0x19: {  /* get an alternate event handler */
    unsigned i;
    uint16_t m = f->cx;
    f->cx = 0;
    for (i = 0; i < NALT; i++) {
      if (alt_h[i].fn && (alt_h[i].mask & 0xe0) == (m & 0xe0)) {
        f->cx = alt_h[i].mask;
        f->bx = FP_SEG(alt_h[i].fn);
        f->dx = FP_OFF(alt_h[i].fn);
      }
    }
    break;
  }
  case 0x1a:  /* sensitivity */
    ptr.sens_x = f->bx >= 1 && f->bx <= 100 ? f->bx : 50;
    ptr.sens_y = f->cx >= 1 && f->cx <= 100 ? f->cx : 50;
    ptr.sens_ds = f->dx >= 1 && f->dx <= 100 ? f->dx : 50;
    break;
  case 0x1b:
    f->bx = ptr.sens_x;
    f->cx = ptr.sens_y;
    f->dx = ptr.sens_ds;
    break;
  case 0x1d:
    video_page(f->bx);
    break;
  case 0x1e:
    f->bx = video_get_page();
    break;
  case 0x1f:  /* disable the driver */
    cursor_hide();
    enabled = 0;
    f->ax = 0x1f;
    f->bx = FP_OFF(old_int33);
    f->es = FP_SEG(old_int33);
    break;
  case 0x20:
    enabled = 1;
    break;
  case 0x22:  /* set the language: only English */
    break;
  case 0x23:
    f->bx = 0;
    break;
  case 0x24:  /* version, device type and IRQ */
    f->bx = (DRV_VERSION_MAJOR << 8) | DRV_VERSION_MINOR;
    f->cx = (uint16_t)((dev.type << 8) | (dev.type == DEV_PS2 ? 0 : dev.irq));
    break;
  case 0x25:  /* general information: a .COM driver, software cursor */
    f->ax = (uint16_t)(video_text() ? 0x0000 : 0x2000);
    f->bx = f->cx = f->dx = 0;
    break;
  case 0x26:  /* largest virtual coordinates */
    f->bx = enabled ? 0 : 0xffff;
    f->cx = video_maxx();
    f->dx = video_maxy();
    break;
  case 0x27:  /* text masks and mickeys */
    f->ax = 0x77ff;
    f->bx = 0x7700;
    f->cx = (uint16_t)ptr.mickx;
    f->dx = (uint16_t)ptr.micky;
    ptr.mickx = ptr.micky = 0;
    break;
  case 0x2a:  /* cursor level, hot spot and type */
    f->ax = (uint16_t)(int16_t)cursor_level();
    f->bx = 0;
    f->cx = 0;
    f->dx = 0;
    break;
  case 0x31:  /* virtual limits */
    f->ax = (uint16_t)ptr.xmin;
    f->bx = (uint16_t)ptr.ymin;
    f->cx = (uint16_t)ptr.xmax;
    f->dx = (uint16_t)ptr.ymax;
    break;
  case 0x32:  /* the functions from 25h that this driver has */
    f->ax = 0xe40c;  /* 25h, 26h, 27h, 2Ah, 31h, 32h */
    break;
  case 0x4d:
    f->es = FP_SEG((void __far *)copyright);
    f->di = FP_OFF((void __far *)copyright);
    break;
  case 0x6d:
    f->es = FP_SEG((void __far *)version_str);
    f->di = FP_OFF((void __far *)version_str);
    break;
  case 0x4352:  /* private: installation check */
    f->ax = 0x5243;
    f->bx = _psp;
    break;
  case 0x4355:  /* private: unload */
    f->ax = (uint16_t)drv_unload();
    break;
  default:
    break;
  }
}
