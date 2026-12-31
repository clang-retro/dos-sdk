/*
 * MOUSE.COM: the command line, the device probes, the interrupt hooks
 * and unload. Refer to docs/mouse/index.md for the options.
 */
#include <string.h>
#include <unistd.h>
#include "driver.h"

void video_set_vga(uint8_t vga);
void ps2_start(void);
void serial_start(void);
void bus_start(void);

/* The private INT 33h functions of this driver. */
#define FN_CHECK  0x4352   /* answers AX = 5243h, BX = segment */
#define FN_UNLOAD 0x4355   /* answers AX = 0 or an error */
#define CHECK_ANSWER 0x5243

static vector old_irq;
extern vector old_int33;

/* ---- Helpers that the resident part uses ------------------------------ */

void pic_set(uint8_t irq, uint8_t on) {
  uint16_t port = irq < 8 ? 0x21 : 0xa1;
  uint8_t bit = (uint8_t)(1 << (irq & 7));
  uint8_t m = (uint8_t)inp(port);
  outp(port, on ? m & ~bit : m | bit);
  if (irq >= 8 && on)
    outp(0x21, inp(0x21) & ~0x04);  /* the cascade, IRQ 2 */
}

/* Restores the vectors and stops the device, then frees the memory of
 * the driver. Returns 0, or 1 when another program hooked a vector after
 * the driver (then nothing changes). The code stays in memory until the
 * call returns, because DOS does not clear a block that it frees. */
int drv_unload(void) {
  uint8_t v = irq_vector(dev.irq);
  unsigned __far *env;
  if (_dos_getvect(0x33) != int33_entry || _dos_getvect(v) != irq_entry ||
      _dos_getvect(0x08) != timer_entry || _dos_getvect(0x10) != video_entry)
    return 1;
  cursor_hide();
  dev.stop();
  _dos_setvect(v, old_irq);
  _dos_setvect(0x08, old_timer);
  _dos_setvect(0x10, old_video);
  _dos_setvect(0x33, old_int33);
  env = MK_FP(_psp, 0x2c);
  if (*env) {
    _dos_freemem(*env);
    *env = 0;
  }
  _dos_freemem(_psp);
  return 0;
}

/* ---- Init part -------------------------------------------------------- */

void say(const char *s) {
  write(1, s, strlen(s));
}

void say_hex(uint16_t v, uint8_t digits) {
  char buf[5];
  uint8_t i;
  for (i = 0; i < digits && i < 4; i++)
    buf[i] = "0123456789ABCDEF"[(v >> ((digits - 1 - i) * 4)) & 15];
  buf[i] = 0;
  say(buf);
}

void wait_ticks(uint16_t ticks) {
  uint16_t start = bios_ticks();
  while ((uint16_t)(bios_ticks() - start) < ticks)
    ;
}

/* Calls INT 33h with AX = FN. Returns AX; BX goes to *BX. */
static uint16_t int33(uint16_t fn, uint16_t *bx) {
  union REGS r;
  r.x.ax = fn;
  r.x.bx = 0;
  int86(0x33, &r, &r);
  if (bx)
    *bx = r.x.bx;
  return r.x.ax;
}

/* Returns 1 when INT 33h points at code (not 0000:0000 or an IRET). */
static int have_int33(void) {
  void __far *v = (void __far *)_dos_getvect(0x33);
  return v && *(uint8_t __far *)v != 0xcf;
}

/* Returns 1 when the BIOS has a VGA (the GC registers can be read). */
static uint8_t is_vga(void) {
  union REGS r;
  r.x.ax = 0x1a00;
  int86(0x10, &r, &r);
  return r.h.al == 0x1a;
}

/* The protocol names of the /M option. */
static const struct {
  const char *name;
  const struct proto *proto;
} proto_names[] = {
  {"MS", &proto_ms},       {"MS3", &proto_ms3}, {"LOGI", &proto_logitech},
  {"WHEEL", &proto_mswheel}, {"MSYS", &proto_msys}, {"SUN", &proto_sun},
  {"MM", &proto_mm},       {"PS2", &proto_ps2}, {"IMPS2", &proto_imps2},
  {"IMEX", &proto_imex},
};

static const char help[] =
    "MOUSE: mouse driver (INT 33h) for PS/2, serial and bus mice and "
    "touchpads.\r\n\r\n"
    "MOUSE [/P | /S[n] | /B] [/M:protocol] [/I:irq] [/A:port] [/W-]\r\n"
    "      [/T- | /T:gestures] [/V] [/U]\r\n\r\n"
    "  /P          use only a PS/2 mouse or touchpad\r\n"
    "  /S[n]       use only a serial mouse (on COMn)\r\n"
    "  /B          use only a bus mouse (InPort or Logitech)\r\n"
    "  /M:protocol MS MS3 LOGI WHEEL MSYS SUN MM PS2 IMPS2 IMEX\r\n"
    "  /I:irq      the IRQ of a serial or bus mouse\r\n"
    "  /A:port     the port of a bus mouse card (hexadecimal)\r\n"
    "  /W-         do not enable the wheel\r\n"
    "  /T-         use a touchpad as a plain PS/2 mouse\r\n"
    "  /T:gestures T tap, E edge scroll, S two-finger scroll\r\n"
    "  /V          show what the driver finds\r\n"
    "  /U          unload the driver\r\n";

/* Parses a number in BASE from S. */
static uint16_t number(const char *s, uint8_t base) {
  uint16_t v = 0;
  for (; *s; s++) {
    char c = *s;
    uint8_t d = (uint8_t)(c >= '0' && c <= '9' ? c - '0'
                          : c >= 'A' && c <= 'F' ? c - 'A' + 10 : 99);
    if (d >= base)
      break;
    v = (uint16_t)(v * base + d);
  }
  return v;
}

/* Changes S to upper case. */
static void upper(char *s) {
  for (; *s; s++)
    if (*s >= 'a' && *s <= 'z')
      *s = (char)(*s - 'a' + 'A');
}

/* Parses one option A into O. Returns 0 for a bad option. */
static int parse(char *a, struct options *o, uint8_t *unload) {
  unsigned i;
  upper(a);
  if (a[0] != '/' && a[0] != '-')
    return 0;
  a++;
  switch (a[0]) {
  case 'P':
    o->want = 'P';
    return 1;
  case 'S':
    o->want = 'S';
    o->com = (uint8_t)(a[1] >= '1' && a[1] <= '4' ? a[1] - '0' : 0);
    return 1;
  case 'B':
    o->want = 'B';
    return 1;
  case 'M':
    for (i = 0; i < sizeof proto_names / sizeof proto_names[0]; i++)
      if (a[1] == ':' && strcmp(a + 2, proto_names[i].name) == 0) {
        o->proto = proto_names[i].proto;
        return 1;
      }
    return 0;
  case 'I':
    o->irq = (uint8_t)number(a + 2, 10);
    return a[1] == ':' && o->irq >= 2 && o->irq <= 15;
  case 'A':
    o->port = number(a + 2, 16);
    return a[1] == ':' && o->port;
  case 'W':
    o->no_wheel = 1;
    return 1;
  case 'T':
    if (a[1] == '-') {
      o->no_touchpad = 1;
      return 1;
    }
    if (a[1] != ':')
      return 0;
    o->tp_flags = 0x80;  /* set, even with no gestures */
    for (a += 2; *a; a++)
      o->tp_flags |= (uint8_t)(*a == 'T' ? TP_TAP : *a == 'E' ? TP_EDGE_SCROLL
                               : *a == 'S' ? TP_TWO_SCROLL : 0);
    return 1;
  case 'V':
    o->verbose = 1;
    return 1;
  case 'U':
    *unload = 1;
    return 1;
  }
  return 0;
}

/* Says what the driver found. */
static void report(void) {
  say("Mouse driver installed: ");
  say(dev.name);
  if (dev.type == DEV_SERIAL) {
    say(", port ");
    say_hex(dev.port, 3);
    say("h");
  } else if (dev.type != DEV_PS2) {
    say(", port ");
    say_hex(dev.port, 3);
    say("h");
  }
  say(", IRQ ");
  if (dev.irq >= 10)
    say("1"), say_hex(dev.irq - 10, 1);
  else
    say_hex(dev.irq, 1);
  say(".\r\n");
}

int main(int argc, char **argv) {
  struct options o;
  uint8_t unload = 0, found = 0;
  uint16_t seg;
  int i;
  memset(&o, 0, sizeof o);
  for (i = 1; i < argc; i++) {
    if (argv[i][0] == '/' && argv[i][1] == '?') {
      say(help);
      return 0;
    }
    if (!parse(argv[i], &o, &unload)) {
      say("Bad option: ");
      say(argv[i]);
      say("\r\n");
      return 2;
    }
  }
  if (have_int33() && int33(FN_CHECK, &seg) == CHECK_ANSWER) {
    if (!unload) {
      say("The driver is already installed.\r\n");
      return 1;
    }
    if (int33(FN_UNLOAD, 0)) {
      say("Cannot unload: another program hooked an interrupt later.\r\n");
      return 1;
    }
    say("Mouse driver unloaded.\r\n");
    return 0;
  }
  if (unload) {
    say("The driver is not installed.\r\n");
    return 1;
  }
  video_set_vga(is_vga());
  if (!o.want || o.want == 'P')
    found = (uint8_t)ps2_probe(&o);
  if (!found && (!o.want || o.want == 'S'))
    found = (uint8_t)serial_probe(&o);
  if (!found && (!o.want || o.want == 'B'))
    found = (uint8_t)bus_probe(&o);
  if (!found) {
    say("No mouse found.\r\n");
    return 1;
  }
  if (have_int33())
    say("Another mouse driver is loaded. This driver replaces it.\r\n");

  driver_reset();
  _disable();
  old_int33 = _dos_getvect(0x33);
  old_irq = _dos_getvect(irq_vector(dev.irq));
  old_timer = _dos_getvect(0x08);
  old_video = _dos_getvect(0x10);
  _dos_setvect(0x33, int33_entry);
  _dos_setvect(irq_vector(dev.irq), irq_entry);
  _dos_setvect(0x08, timer_entry);
  _dos_setvect(0x10, video_entry);
  _enable();
  if (dev.type == DEV_PS2)
    ps2_start();
  else if (dev.type == DEV_SERIAL)
    serial_start();
  else
    bus_start();
  report();
  /* A resident program keeps its handles open: close them. The driver
   * does not use its environment block: give it back to DOS. */
  for (i = 0; i < 5; i++)
    close(i);
  {
    unsigned __far *env = MK_FP(_psp, 0x2c);
    if (*env) {
      _dos_freemem(*env);
      *env = 0;
    }
  }
  _dos_keep(0, 0);
  return 0;
}
