/*
 * The serial device class: a mouse on COM1 to COM4 (8250 or 16550 UART)
 * at 1200 baud.
 *
 * The probe drops and raises DTR and RTS, which makes a Microsoft
 * compatible mouse send its ID: "M" (Microsoft, 2 buttons), "M3"
 * (Logitech, 3 buttons) or "MZ" (wheel). Mouse Systems, Sun and MM
 * Series mice send no ID: give their protocol on the command line.
 */
#include "driver.h"

/* UART registers, from the port base. */
#define RBR 0  /* receive buffer; with DLAB: divisor low */
#define IER 1  /* interrupt enable; with DLAB: divisor high */
#define IIR 2  /* interrupt identification; write: FIFO control */
#define LCR 3  /* line control */
#define MCR 4  /* modem control */
#define LSR 5  /* line status */
#define SCR 7  /* scratch */

#define LSR_DATA 0x01
#define MCR_DTR  0x01
#define MCR_RTS  0x02
#define MCR_OUT2 0x08  /* lets the UART drive its IRQ line */

/* Line control for 1200 baud: 7N1 for the Microsoft family, 8N1 for
 * Mouse Systems and Sun, 8 bits odd parity for MM Series. */
static uint8_t line_control(const struct proto *p) {
  if (p == &proto_msys || p == &proto_sun)
    return 0x03;
  if (p == &proto_mm)
    return 0x0b;
  return 0x02;
}

/* ---- Resident part ---------------------------------------------------- */

/* The serial IRQ: decodes each byte that waits in the UART. */
static void serial_service(void) {
  struct ptr_report r;
  uint16_t base = dev.port;
  uint8_t n = 16;
  decoder_gap(&dec, bios_ticks());
  while (n-- && (inp(base + LSR) & LSR_DATA)) {
    uint8_t b = (uint8_t)inp(base + RBR);
    if (decoder_feed(&dec, b, &r))
      deliver(&r);
  }
  pic_eoi(dev.irq);
}

/* Stops the UART interrupts, for unload. */
static void serial_stop(void) {
  outp(dev.port + IER, 0);
  outp(dev.port + MCR, 0);
  pic_set(dev.irq, 0);
}

/* ---- Init part -------------------------------------------------------- */

/* Returns 1 when a UART answers at BASE. */
static int uart_present(uint16_t base) {
  uint8_t old = (uint8_t)inp(base + SCR);
  int ok;
  outp(base + SCR, 0x5a);
  ok = inp(base + SCR) == 0x5a;
  outp(base + SCR, old);
  /* An 8250 has no scratch register: try the line control register. */
  if (!ok) {
    old = (uint8_t)inp(base + LCR);
    outp(base + LCR, 0x1b);
    ok = inp(base + LCR) == 0x1b;
    outp(base + LCR, old);
  }
  return ok;
}

/* Sets 1200 baud and the line control LC, with no interrupts. */
static void uart_setup(uint16_t base, uint8_t lc) {
  outp(base + IER, 0);
  outp(base + LCR, 0x80);
  outp(base + RBR, 96);  /* 115200 / 1200 */
  outp(base + IER, 0);
  outp(base + LCR, lc);
  outp(base + IIR, 0);   /* no FIFO */
}

/* Resets the mouse on BASE and reads its ID into BUF. Returns the
 * number of bytes. */
static uint8_t read_id(uint16_t base, uint8_t *buf, uint8_t max) {
  uint8_t n = 0;
  uint16_t start;
  outp(base + MCR, 0);
  wait_ticks(3);
  while (inp(base + LSR) & LSR_DATA)
    (void)inp(base + RBR);
  outp(base + MCR, MCR_DTR | MCR_RTS);
  start = bios_ticks();
  while ((uint16_t)(bios_ticks() - start) < 5 && n < max) {
    if (inp(base + LSR) & LSR_DATA)
      buf[n++] = (uint8_t)(inp(base + RBR) & 0x7f);
  }
  return n;
}

/* Chooses the protocol from the ID bytes. Returns NULL when there is no
 * Microsoft compatible mouse. */
static const struct proto *id_proto(const uint8_t *id, uint8_t n) {
  uint8_t i;
  for (i = 0; i < n; i++) {
    if (id[i] != 'M')
      continue;
    if (i + 1 < n && id[i + 1] == 'Z')
      return &proto_mswheel;
    if (i + 1 < n && id[i + 1] == '3')
      return &proto_logitech;
    return &proto_ms;
  }
  return 0;
}

/* Tries the mouse on COM port N (1 to 4). Returns 1 when it uses it. */
static int try_port(const struct options *o, uint8_t n) {
  uint16_t base = *(uint16_t __far *)MK_FP(0x40, (n - 1) * 2);
  const struct proto *p;
  uint8_t id[32], len;
  if (!base && n > 2 && o->com)
    base = n == 3 ? 0x3e8 : 0x2e8;
  if (!base || !uart_present(base))
    return 0;
  p = o->proto;
  uart_setup(base, line_control(p ? p : &proto_ms));
  len = read_id(base, id, sizeof id);
  if (o->verbose) {
    uint8_t i;
    say("COM");
    say_hex(n, 1);
    say(" ID:");
    for (i = 0; i < len; i++) {
      say(" ");
      say_hex(id[i], 2);
    }
    say("\r\n");
  }
  if (!p) {
    p = id_proto(id, len);
    if (!p)
      return 0;
    if (p == &proto_mswheel && o->no_wheel)
      p = &proto_logitech;
  }
  decoder_init(&dec, p, 0);
  dev.name = p->name;
  dev.type = DEV_SERIAL;
  dev.port = base;
  dev.irq = o->irq ? o->irq : (n & 1) ? 4 : 3;
  dev.service = serial_service;
  dev.stop = serial_stop;
  return 1;
}

int serial_probe(const struct options *o) {
  uint8_t n;
  if (o->com)
    return try_port(o, o->com);
  for (n = 1; n <= 4; n++)
    if (try_port(o, n))
      return 1;
  return 0;
}

/* Turns on the UART interrupt. Call it after the IRQ vector points at
 * the driver. */
void serial_start(void) {
  uint16_t base = dev.port;
  outp(base + MCR, MCR_DTR | MCR_RTS | MCR_OUT2);
  while (inp(base + LSR) & LSR_DATA)
    (void)inp(base + RBR);
  (void)inp(base + IIR);
  outp(base + IER, 0x01);
  pic_set(dev.irq, 1);
}
