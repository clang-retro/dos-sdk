/*
 * The PS/2 device class: a mouse or touchpad on the auxiliary port of the
 * 8042 keyboard controller, IRQ 12.
 *
 * The probe resets the device and finds what it is: a Synaptics or ALPS
 * touchpad (put in absolute mode), an IntelliMouse Explorer (wheel and 5
 * buttons), an IntelliMouse (wheel) or a standard PS/2 mouse. Refer to
 * docs/mouse/protocols.md.
 */
#include "driver.h"

#define KBC_DATA 0x60
#define KBC_STAT 0x64     /* read: status; write: command */
#define ST_OUT   0x01     /* output buffer full */
#define ST_IN    0x02     /* input buffer full */
#define ST_AUX   0x20     /* the output byte is from the aux device */
#define PS2_IRQ  12

/* Device commands. */
#define CMD_SCALE11  0xe6
#define CMD_SCALE21  0xe7
#define CMD_SETRES   0xe8
#define CMD_STATUS   0xe9
#define CMD_GETID    0xf2
#define CMD_SETRATE  0xf3
#define CMD_ENABLE   0xf4
#define CMD_DISABLE  0xf5
#define CMD_RESET    0xff
#define ACK          0xfa
#define RESEND       0xfe

/* ---- Resident part ---------------------------------------------------- */

/* IRQ 12: reads one byte of the aux device and decodes it. */
static void ps2_service(void) {
  struct ptr_report r;
  uint8_t st = (uint8_t)inp(KBC_STAT);
  if ((st & (ST_OUT | ST_AUX)) == (ST_OUT | ST_AUX)) {
    uint8_t b = (uint8_t)inp(KBC_DATA);
    decoder_gap(&dec, bios_ticks());
    if (decoder_feed(&dec, b, &r))
      deliver(&r);
  }
  pic_eoi(PS2_IRQ);
}

/* Waits until the controller can take a byte. Returns 0 on time out. */
static int kbc_ready(void) {
  uint16_t n;
  for (n = 0; n < 0xffff; n++)
    if (!(inp(KBC_STAT) & ST_IN))
      return 1;
  return 0;
}

/* Sends a command to the controller. */
static void kbc_cmd(uint8_t c) {
  kbc_ready();
  outp(KBC_STAT, c);
}

/* Stops the mouse: no data, no IRQ 12. Used to unload. */
static void ps2_stop(void) {
  kbc_cmd(0xa7);  /* disable the aux port */
  pic_set(PS2_IRQ, 0);
}

/* ---- Init part -------------------------------------------------------- */

/* Reads a byte from the controller in at most TICKS timer ticks. Returns
 * the byte, or -1 on time out. */
static int kbc_read(uint16_t ticks) {
  uint16_t start = bios_ticks();
  do {
    if (inp(KBC_STAT) & ST_OUT)
      return inp(KBC_DATA);
  } while ((uint16_t)(bios_ticks() - start) <= ticks);
  return -1;
}

/* Reads a byte that the controller sends at once (with interrupts off,
 * when the timer does not count). Returns the byte, or -1. */
static int kbc_read_now(void) {
  uint16_t n;
  for (n = 0; n < 0xffff; n++)
    if (inp(KBC_STAT) & ST_OUT)
      return inp(KBC_DATA);
  return -1;
}

/* Discards the bytes that wait in the controller. */
static void kbc_flush(void) {
  uint16_t n;
  for (n = 0; n < 64 && (inp(KBC_STAT) & ST_OUT); n++)
    (void)inp(KBC_DATA);
}

/* Reads the controller command byte. Call it with interrupts off: the
 * byte would make a keyboard IRQ. */
static int kbc_get_ccb(void) {
  kbc_cmd(0x20);
  return kbc_read_now();
}

/* Writes the controller command byte. */
static void kbc_set_ccb(uint8_t v) {
  kbc_cmd(0x60);
  kbc_ready();
  outp(KBC_DATA, v);
}

/* Sends byte B to the aux device and reads the acknowledge. Returns 1
 * on ACK. */
static int aux_send(uint8_t b) {
  int tries, r;
  for (tries = 0; tries < 3; tries++) {
    kbc_cmd(0xd4);
    kbc_ready();
    outp(KBC_DATA, b);
    r = kbc_read(3);
    if (r == ACK)
      return 1;
    if (r != RESEND)
      return 0;
  }
  return 0;
}

/* Sends command C and reads N reply bytes into OUT. Returns 1 on
 * success. */
static int aux_cmd(uint8_t c, uint8_t *out, uint8_t n) {
  uint8_t i;
  if (!aux_send(c))
    return 0;
  for (i = 0; i < n; i++) {
    int r = kbc_read(3);
    if (r < 0)
      return 0;
    out[i] = (uint8_t)r;
  }
  return 1;
}

/* Sends command C with the argument A. */
static int aux_cmd_arg(uint8_t c, uint8_t a) {
  return aux_send(c) && aux_send(a);
}

/* Sets the sample rate to each of the three rates in turn: the knock
 * sequences that turn on the wheel modes. Returns the device ID. */
static int knock(uint8_t a, uint8_t b, uint8_t c) {
  uint8_t id;
  if (!aux_cmd_arg(CMD_SETRATE, a) || !aux_cmd_arg(CMD_SETRATE, b) ||
      !aux_cmd_arg(CMD_SETRATE, c) || !aux_cmd(CMD_GETID, &id, 1))
    return -1;
  return id;
}

/* Sends the 8-bit argument A as four "set resolution" commands, two
 * bits each, the high bits first. Synaptics uses this to send special
 * commands. */
static int syn_arg(uint8_t a) {
  int8_t s;
  for (s = 6; s >= 0; s -= 2)
    if (!aux_cmd_arg(CMD_SETRES, (uint8_t)((a >> s) & 3)))
      return 0;
  return 1;
}

/* Sends Synaptics query Q and reads the 3-byte answer into OUT. */
static int syn_query(uint8_t q, uint8_t *out) {
  return syn_arg(q) && aux_cmd(CMD_STATUS, out, 3);
}

/* Finds a Synaptics touchpad and puts it in absolute mode with W.
 * Returns 1 when it did. */
static int synaptics(const struct options *o) {
  uint8_t id[3], cap[3];
  uint8_t mode;
  if (!syn_query(0x00, id) || id[1] != 0x47)
    return 0;
  if (o->verbose) {
    say("Synaptics touchpad, version ");
    say_hex(id[2] & 0x0f, 1);
    say(".");
    say_hex(id[0], 2);
    say("\r\n");
  }
  if (o->no_touchpad)
    return 0;
  if (!syn_query(0x02, cap))
    cap[0] = 0;
  /* Mode: absolute, 80 packets each second, W mode when the pad has the
   * extended capabilities. "Set sample rate 20" stores the mode. */
  mode = (uint8_t)((cap[0] & 0x80) ? 0xc1 : 0xc0);
  if (!syn_arg(mode) || !aux_cmd_arg(CMD_SETRATE, 0x14))
    return 0;
  touchpad_init(&pad, 1472, 5472, 0x1fff - 4448, 0x1fff - 1408, 1, 6);
  pad.has_w = (uint8_t)((mode & 1) != 0);
  if (o->tp_flags)
    pad.flags = (uint8_t)(o->tp_flags & TP_ALL);
  decoder_init(&dec, &proto_synaptics, &pad);
  dev.name = "Synaptics touchpad";
  return 1;
}

/* Sends command C three times and then "status request". */
static int alps_report(uint8_t c, uint8_t *out) {
  return aux_send(c) && aux_send(c) && aux_send(c) &&
         aux_cmd(CMD_STATUS, out, 3);
}

/* Finds an ALPS touchpad that speaks protocol version 2 and puts it in
 * absolute mode. Returns 1 when it did. */
static int alps(const struct options *o) {
  /* The E7 reports of version 2 pads. */
  static const uint8_t sig[][3] = {
    {0x73, 0x02, 0x0a}, {0x73, 0x02, 0x14}, {0x73, 0x02, 0x50},
    {0x63, 0x02, 0x0a}, {0x63, 0x02, 0x14}, {0x63, 0x02, 0x28},
    {0x63, 0x02, 0x3c}, {0x63, 0x02, 0x50},
  };
  uint8_t e6[3], e7[3];
  unsigned i;
  if (!alps_report(CMD_SCALE11, e6) || e6[0] != 0 || e6[1] != 0 ||
      (e6[2] != 0x0a && e6[2] != 0x64))
    return 0;
  if (!alps_report(CMD_SCALE21, e7))
    return 0;
  for (i = 0; i < sizeof sig / sizeof sig[0]; i++)
    if (e7[0] == sig[i][0] && e7[1] == sig[i][1] && e7[2] == sig[i][2])
      break;
  if (o->verbose) {
    say("ALPS touchpad, E7 report ");
    say_hex(e7[0], 2);
    say_hex(e7[1], 2);
    say_hex(e7[2], 2);
    say(i < sizeof sig / sizeof sig[0] ? "\r\n" : " (not version 2)\r\n");
  }
  if (o->no_touchpad || i == sizeof sig / sizeof sig[0])
    return 0;
  /* Four "disable" commands and then "enable" turn on absolute mode. */
  if (!aux_send(CMD_DISABLE) || !aux_send(CMD_DISABLE) ||
      !aux_send(CMD_DISABLE) || !aux_send(CMD_DISABLE) ||
      !aux_send(CMD_ENABLE) || !aux_send(CMD_DISABLE))
    return 0;
  touchpad_init(&pad, 0, 1023, 0, 767, 2, 3);
  pad.z_touch = 25;
  pad.z_release = 20;
  pad.has_w = 0;
  if (o->tp_flags)
    pad.flags = (uint8_t)(o->tp_flags & TP_ALL);
  decoder_init(&dec, &proto_alps, &pad);
  dev.name = "ALPS touchpad";
  return 1;
}

/* Finds the wheel and the extra buttons of a mouse. */
static void wheel_mouse(const struct options *o) {
  const struct proto *p = &proto_ps2;
  const struct proto *want = o->proto;
  /* A protocol from the command line limits the knocks, so the mouse
   * sends the packets of that protocol. */
  if (!o->no_wheel && want != &proto_ps2 && knock(200, 100, 80) == 3) {
    p = &proto_imps2;
    if (want != &proto_imps2 && knock(200, 200, 80) == 4)
      p = &proto_imex;
  }
  decoder_init(&dec, p, 0);
  dev.name = p->name;
}

int ps2_probe(const struct options *o) {
  int ccb, r;
  uint8_t id;
  /* Stop the keyboard while the probe uses the controller, so the
   * keyboard IRQ does not take the bytes of the mouse. */
  _disable();
  kbc_cmd(0xad);
  kbc_flush();
  ccb = kbc_get_ccb();
  _enable();
  if (ccb < 0)
    goto fail;
  /* No IRQ 12 and the aux clock on while the probe runs. */
  kbc_set_ccb((uint8_t)(ccb & ~0x22));
  kbc_cmd(0xa8);
  if (!aux_send(CMD_RESET))
    goto fail;
  /* The self test takes up to about 0.5 seconds. */
  r = kbc_read(18);
  if (r != 0xaa)
    goto fail;
  (void)kbc_read(3);  /* the device ID, 00h */
  if (!(o->proto && o->proto->size != 6) &&
      (synaptics(o) || alps(o))) {
    /* The pad is in absolute mode. */
  } else {
    /* A pad that is not in absolute mode, or a touchpad probe that did
     * not end, works as a mouse after a reset. */
    if (!aux_send(CMD_RESET) || kbc_read(18) != 0xaa)
      goto fail;
    (void)kbc_read(3);
    wheel_mouse(o);
    aux_cmd_arg(CMD_SETRATE, 100);
    aux_cmd_arg(CMD_SETRES, 3);
    aux_send(CMD_SCALE11);
  }
  if (!aux_cmd(CMD_GETID, &id, 1))
    goto fail;
  dev.type = DEV_PS2;
  dev.irq = PS2_IRQ;
  dev.port = KBC_DATA;
  dev.service = ps2_service;
  dev.stop = ps2_stop;
  return 1;
fail:
  if (ccb >= 0)
    kbc_set_ccb((uint8_t)ccb);
  kbc_cmd(0xae);
  return 0;
}

/* Turns on the data of the device and IRQ 12, and the keyboard again.
 * Call it after the IRQ 12 vector points at the driver. */
void ps2_start(void) {
  int ccb;
  aux_send(CMD_ENABLE);
  _disable();
  /* Bytes that came before the IRQ is on would stay in the controller
   * and stop the IRQ: discard them. */
  kbc_flush();
  ccb = kbc_get_ccb();
  if (ccb >= 0)
    kbc_set_ccb((uint8_t)((ccb | 0x02) & ~0x20));
  kbc_cmd(0xae);
  _enable();
  pic_set(PS2_IRQ, 1);
}
