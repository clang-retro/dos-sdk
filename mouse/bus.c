/*
 * The bus mouse device class: a Microsoft InPort or a Logitech bus mouse
 * card at port 23Ch (or 238h).
 *
 * Both cards make an IRQ at a fixed rate (30 each second) while their
 * interrupts are on. The probe finds the IRQ line: it turns the card
 * interrupts on and off and looks at the request register of the
 * interrupt controller.
 */
#include "driver.h"

/* InPort registers: the address register at base + 0 selects the
 * register that base + 1 reads or writes; base + 2 gives the ID. */
#define INP_BTN    0x00
#define INP_X      0x01
#define INP_Y      0x02
#define INP_MODE   0x07
#define INP_RESET  0x80
#define INP_IRQ30  0x11   /* timer IRQ at 30 each second */
#define INP_HOLD   0x20   /* hold the counters while they are read */
#define INP_ID     0xde

/* Logitech registers: data at base + 0, signature at base + 1, control
 * at base + 2, configuration at base + 3. */
#define LOGI_CONFIG    0x91
#define LOGI_SIGNATURE 0xa5
#define LOGI_IRQ_ON    0x00
#define LOGI_IRQ_OFF   0x10

/* ---- Resident part ---------------------------------------------------- */

static void inport_service(void) {
  struct ptr_report r;
  uint16_t b = dev.port;
  uint8_t btn, x, y;
  outp(b, INP_MODE);
  outp(b + 1, INP_IRQ30 | INP_HOLD);
  outp(b, INP_X);
  x = (uint8_t)inp(b + 1);
  outp(b, INP_Y);
  y = (uint8_t)inp(b + 1);
  outp(b, INP_BTN);
  btn = (uint8_t)inp(b + 1);
  outp(b, INP_MODE);
  outp(b + 1, INP_IRQ30);
  decode_inport(btn, x, y, &r);
  if (r.dx || r.dy || r.buttons != dec.buttons) {
    dec.buttons = r.buttons;
    deliver(&r);
  }
  pic_eoi(dev.irq);
}

static void logi_service(void) {
  struct ptr_report r;
  uint16_t b = dev.port;
  uint8_t nib[4], i;
  for (i = 0; i < 4; i++) {
    outp(b + 2, 0x80 | (i << 5));
    nib[i] = (uint8_t)inp(b);
  }
  outp(b + 2, LOGI_IRQ_ON);
  decode_logibus(nib, &r);
  if (r.dx || r.dy || r.buttons != dec.buttons) {
    dec.buttons = r.buttons;
    deliver(&r);
  }
  pic_eoi(dev.irq);
}

static void inport_stop(void) {
  outp(dev.port, INP_MODE);
  outp(dev.port + 1, 0);
  pic_set(dev.irq, 0);
}

static void logi_stop(void) {
  outp(dev.port + 2, LOGI_IRQ_OFF);
  pic_set(dev.irq, 0);
}

/* ---- Init part -------------------------------------------------------- */

/* Reads the interrupt request registers of both controllers. */
static uint16_t pic_irr(void) {
  outp(0x20, 0x0a);
  outp(0xa0, 0x0a);
  return (uint16_t)(inp(0x20) | (inp(0xa0) << 8));
}

/* Finds the IRQ line that ON(port) and OFF(port) control: IRQ 2 to 7.
 * Returns 0 when no line follows them. */
static uint8_t find_irq(uint16_t port, void (*on)(uint16_t),
                        void (*off)(uint16_t)) {
  uint16_t seen_on = 0, seen_off = 0, start;
  uint8_t irq;
  _disable();
  on(port);
  for (start = 0; start < 0x4000; start++)
    seen_on |= pic_irr();
  off(port);
  for (start = 0; start < 0x400; start++)
    (void)pic_irr();
  for (start = 0; start < 0x4000; start++)
    seen_off |= pic_irr();
  _enable();
  for (irq = 2; irq <= 7; irq++)
    if ((seen_on & ~seen_off) & (1u << irq))
      return irq;
  return 0;
}

static void inport_on(uint16_t p) {
  outp(p, INP_MODE);
  outp(p + 1, INP_IRQ30);
}

static void inport_off(uint16_t p) {
  outp(p, INP_MODE);
  outp(p + 1, 0);
}

static void logi_on(uint16_t p) { outp(p + 2, LOGI_IRQ_ON); }
static void logi_off(uint16_t p) { outp(p + 2, LOGI_IRQ_OFF); }

/* Returns 1 when an InPort answers at PORT: its ID register gives DEh,
 * then the version, in turn. */
static int inport_present(uint16_t p) {
  uint8_t a = (uint8_t)inp(p + 2), b = (uint8_t)inp(p + 2);
  if (a != INP_ID)
    a = b, b = (uint8_t)inp(p + 2);
  return a == INP_ID && inp(p + 2) == INP_ID;
}

/* Returns 1 when a Logitech bus card answers at PORT. */
static int logi_present(uint16_t p) {
  uint8_t v;
  outp(p + 3, LOGI_CONFIG);
  outp(p + 1, LOGI_SIGNATURE);
  v = (uint8_t)inp(p + 1);
  if (v != LOGI_SIGNATURE)
    return 0;
  outp(p + 1, 0x5a);
  return inp(p + 1) == 0x5a;
}

/* Tries the bus cards at PORT. */
static int try_port(const struct options *o, uint16_t p) {
  if (inport_present(p)) {
    outp(p, INP_RESET);
    dev.name = "InPort bus mouse";
    dev.type = DEV_INPORT;
    dev.service = inport_service;
    dev.stop = inport_stop;
    dev.irq = o->irq ? o->irq : find_irq(p, inport_on, inport_off);
    inport_off(p);
  } else if (logi_present(p)) {
    dev.name = "Logitech bus mouse";
    dev.type = DEV_BUS;
    dev.service = logi_service;
    dev.stop = logi_stop;
    dev.irq = o->irq ? o->irq : find_irq(p, logi_on, logi_off);
    logi_off(p);
  } else {
    return 0;
  }
  if (!dev.irq) {
    say("Bus mouse found, but not its IRQ. Use /I.\r\n");
    return 0;
  }
  dev.port = p;
  decoder_init(&dec, &proto_ps2, 0);
  return 1;
}

int bus_probe(const struct options *o) {
  if (o->port)
    return try_port(o, o->port);
  return try_port(o, 0x23c) || try_port(o, 0x238);
}

/* Turns on the card interrupts. Call it after the IRQ vector points at
 * the driver. */
void bus_start(void) {
  if (dev.type == DEV_INPORT)
    inport_on(dev.port);
  else
    logi_on(dev.port);
  pic_set(dev.irq, 1);
}
