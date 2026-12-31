/*
 * Declarations that the parts of the resident driver share.
 */
#ifndef MOUSE_DRIVER_H
#define MOUSE_DRIVER_H

#include <stdint.h>
#include <dos.h>
#include <conio.h>
#include "entry.h"
#include "decode.h"
#include "touchpad.h"
#include "pointer.h"

#define DRV_VERSION_MAJOR 8   /* the INT 33h version that we report */
#define DRV_VERSION_MINOR 0x20

/* INT 33h function 24h device types. */
#define DEV_BUS    1
#define DEV_SERIAL 2
#define DEV_INPORT 3
#define DEV_PS2    4

/* The registers of the caller, as entry.S saves them on its stack. */
struct frame {
  uint16_t es, ds, di, si, bp, bx, dx, cx, ax, ip, cs, flags;
};

/* The frame of the current call. entry.S sets them. */
extern uint16_t frame_ss, frame_sp;

/* Returns the frame of the current call. */
static inline struct frame __far *cur_frame(void) {
  return (struct frame __far *)MK_FP(frame_ss, frame_sp);
}

/* The active device. A device class (ps2.c, serial.c, bus.c) fills it
 * when its probe finds a device. */
struct device {
  const char *name;       /* the name of the hardware, for messages */
  uint8_t type;           /* DEV_* */
  uint8_t irq;            /* IRQ line */
  uint16_t port;          /* I/O port, or 0 */
  void (*service)(void);  /* reads the device in its IRQ */
  void (*stop)(void);     /* stops the device, for unload */
};

typedef void(__interrupt __far *vector)();

extern struct device dev;
extern struct decoder dec;
extern struct touchpad pad;
extern struct pointer ptr;

/* Driver stack and the interrupt entries (entry.S). */
extern char drv_stack[DRV_STACK_SIZE];
extern vector old_timer, old_video;
extern uint8_t cursor_drawn;
void __interrupt __far int33_entry(void);
void __interrupt __far irq_entry(void);
void __interrupt __far timer_entry(void);
void __interrupt __far video_entry(void);

/* int33.c */
void deliver(const struct ptr_report *r);
void driver_reset(void);

/* main.c: unloads the driver. Returns 0, or 1 when a vector moved. */
int drv_unload(void);

/* Sends the end of interrupt for IRQ to the interrupt controllers. */
static inline void pic_eoi(uint8_t irq) {
  if (irq >= 8)
    outp(0xa0, 0x20);
  outp(0x20, 0x20);
}

/* Returns the interrupt vector of IRQ. */
static inline uint8_t irq_vector(uint8_t irq) {
  return (uint8_t)(irq < 8 ? 0x08 + irq : 0x70 + irq - 8);
}

/* Unmasks (ON 1) or masks IRQ in the interrupt controllers. */
void pic_set(uint8_t irq, uint8_t on);

/* Returns the BIOS timer tick count (0040:006Ch). */
static inline uint16_t bios_ticks(void) {
  return *(volatile uint16_t __far *)MK_FP(0x40, 0x6c);
}

/* Waits TICKS timer ticks; interrupts must be on. Init code only. */
void wait_ticks(uint16_t ticks);

/* cursor.c */
void video_detect(void);
void cursor_reset(void);
void cursor_show(void);
void cursor_hide(void);
void cursor_moved(void);
void cursor_text(uint16_t type, uint16_t smask, uint16_t cmask);
void cursor_graphics(int16_t hx, int16_t hy, const uint16_t __far *masks);
void cursor_exclude(int16_t x1, int16_t y1, int16_t x2, int16_t y2);
int8_t cursor_level(void);
uint16_t video_maxx(void);
uint16_t video_maxy(void);
uint8_t video_text(void);
uint8_t video_xshift(void);
uint8_t video_yshift(void);
void video_page(uint16_t page);
uint16_t video_get_page(void);

/* The command line options that the device probes use. */
struct options {
  uint8_t want;               /* 0 any device, or 'P', 'S' or 'B' */
  uint8_t com;                /* serial port 1 to 4, or 0 for any */
  uint8_t irq;                /* IRQ, or 0 for the default */
  uint16_t port;              /* bus mouse port, or 0 for any */
  const struct proto *proto;  /* the protocol, or NULL to detect */
  uint8_t no_touchpad;        /* use a touchpad as a PS/2 mouse */
  uint8_t no_wheel;           /* do not enable the wheel */
  uint8_t tp_flags;           /* touchpad gestures (TP_*) */
  uint8_t verbose;            /* show what the probes find */
};

/* Writes S to the console (init code). */
void say(const char *s);
/* Writes V as hexadecimal with DIGITS digits (init code). */
void say_hex(uint16_t v, uint8_t digits);

/* Device classes. Each probe returns 1 and fills dev when it finds a
 * device. Init code. */
int ps2_probe(const struct options *o);
int serial_probe(const struct options *o);
int bus_probe(const struct options *o);

#endif
