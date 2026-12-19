/* pktdrv.c - the packet driver: finding it, its handle, and the frames.
 * The receiver is the real-mode code of pktstub.S in a block of DOS
 * memory, with 8 slots for the frames that come in. The library takes the
 * frames from the slots when it polls (dosnet_poll).
 *
 * The two DOS targets differ in how they reach DOS memory and call the
 * driver: these are the functions under "Platform".
 *
 * Copyright (C) clang-retro contributors.
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception */
#include "pktdrv.h"

#include <stdlib.h>
#include <string.h>

#ifdef __I86__
#include <dos.h>
#include <i86.h>
#include <malloc.h>
#else
#include <dpmi.h>
#endif

extern const char __dosnet_pktstub[];
extern const char __dosnet_pktstub_end[];

/* The registers of a call to the driver. */
struct pd_regs {
  uint16_t ax, bx, cx, dx, si, di, ds, es;
  int cf;
};

/* ------------------------------------------------------------------ */
/* Platform */

#ifdef __I86__
typedef volatile uint8_t __far *blk_ptr;

/* Calls INT vec with *r; sets r from the result. */
static void pd_int(int vec, struct pd_regs *r) {
  union REGS in, out;
  struct SREGS sr;
  segread(&sr);
  in.x.ax = r->ax;
  in.x.bx = r->bx;
  in.x.cx = r->cx;
  in.x.dx = r->dx;
  in.x.si = r->si;
  in.x.di = r->di;
  sr.ds = r->ds;
  sr.es = r->es;
  int86x(vec, &in, &out, &sr);
  r->ax = out.x.ax;
  r->bx = out.x.bx;
  r->cx = out.x.cx;
  r->dx = out.x.dx;
  r->si = out.x.si;
  r->di = out.x.di;
  r->ds = sr.ds;
  r->es = sr.es;
  r->cf = out.x.cflag != 0;
}

/* Allocates a block of size bytes at offset 0 of a segment. Gives the
 * segment, or 0. */
static uint16_t blk_alloc(unsigned size) {
  void __far *p = _fmalloc(size + 15);
  if (!p) return 0;
  return FP_SEG(p) + (FP_OFF(p) + 15) / 16;
}

/* The block at a segment. */
static blk_ptr blk_at(uint16_t seg) { return (blk_ptr)MK_FP(seg, 0); }

/* Copies n bytes into the block. */
static void blk_put(blk_ptr b, unsigned off, const void *src, unsigned n) {
  _fmemcpy((void __far *)(b + off), src, n);
}

/* Copies n bytes from the block. */
static void blk_get(void *dst, blk_ptr b, unsigned off, unsigned n) {
  _fmemcpy(dst, (const void __far *)(b + off), n);
}

/* The handler of a real-mode interrupt vector, as a block pointer. */
static blk_ptr vector_handler(int vec) {
  return (blk_ptr)(void __far *)_dos_getvect(vec);
}
#else
typedef volatile uint8_t *blk_ptr;

/* Calls the real-mode INT vec with *r; sets r from the result. */
static void pd_int(int vec, struct pd_regs *r) {
  __dpmi_regs d;
  memset(&d, 0, sizeof(d));
  d.x.ax = r->ax;
  d.x.bx = r->bx;
  d.x.cx = r->cx;
  d.x.dx = r->dx;
  d.x.si = r->si;
  d.x.di = r->di;
  d.x.ds = r->ds;
  d.x.es = r->es;
  if (__dpmi_int(vec, &d) != 0) {
    r->cf = 1;
    r->dx = 0xff00;
    return;
  }
  r->ax = d.x.ax;
  r->bx = d.x.bx;
  r->cx = d.x.cx;
  r->dx = d.x.dx;
  r->si = d.x.si;
  r->di = d.x.di;
  r->ds = d.x.ds;
  r->es = d.x.es;
  r->cf = (d.x.flags & 1) != 0;
}

/* Allocates size bytes of DOS memory. Gives the segment, or 0. */
static uint16_t blk_alloc(unsigned size) {
  int sel;
  int seg = __dpmi_allocate_dos_memory((size + 15) / 16, &sel);
  return seg < 0 ? 0 : (uint16_t)seg;
}

/* The block at a segment: the first megabyte is at its linear address. */
static blk_ptr blk_at(uint16_t seg) { return (blk_ptr)((uintptr_t)seg << 4); }

/* Copies n bytes into the block. */
static void blk_put(blk_ptr b, unsigned off, const void *src, unsigned n) {
  memcpy((void *)(b + off), src, n);
}

/* Copies n bytes from the block. */
static void blk_get(void *dst, blk_ptr b, unsigned off, unsigned n) {
  memcpy(dst, (const void *)(b + off), n);
}

/* The handler of a real-mode interrupt vector, from the vector table at
 * linear address 0. */
static blk_ptr vector_handler(int vec) {
  volatile uint16_t *ivt = (volatile uint16_t *)(uintptr_t)(vec * 4);
  return (blk_ptr)(((uintptr_t)ivt[1] << 4) + ivt[0]);
}
#endif

/* ------------------------------------------------------------------ */

static int pd_vector;
static uint16_t pd_handle;
static uint16_t blk_seg;
static blk_ptr blk;
static uint8_t pd_mac[6];

/* Reads a word of the block. */
static uint16_t blk_word(unsigned off) {
  return (uint16_t)(blk[off] | (blk[off + 1] << 8));
}

/* Writes a word of the block. */
static void blk_set_word(unsigned off, uint16_t v) {
  blk[off] = (uint8_t)v;
  blk[off + 1] = (uint8_t)(v >> 8);
}

/* True if vec has a packet driver: "PKT DRVR" 3 bytes into its handler. */
static int has_driver(int vec) {
  static const char sig[] = "PKT DRVR";
  blk_ptr h = vector_handler(vec);
  for (int i = 0; i < 8; i++)
    if (h[3 + i] != (uint8_t)sig[i]) return 0;
  return 1;
}

/* Finds the vector of the driver. Gives it, or 0. */
static int find_vector(void) {
  const char *env = getenv("PKTINT");
  if (env) {
    int v = (int)strtol(env, NULL, 16);
    return v >= 0x60 && v <= 0x80 && has_driver(v) ? v : 0;
  }
  for (int v = 0x60; v <= 0x80; v++)
    if (has_driver(v)) return v;
  return 0;
}

/* Finds the packet driver, installs the receiver and gets the MAC address. */
int pktdrv_open(void) {
  if (pd_vector) return 0;
  int vec = find_vector();
  if (!vec) return -1;
  unsigned stub = (unsigned)(__dosnet_pktstub_end - __dosnet_pktstub);
  if (stub > PKT_BLK_STUB_MAX) return -1;
  if (!blk_seg) {
    blk_seg = blk_alloc(PKT_BLK_SIZE);
    if (!blk_seg) return -1;
    blk = blk_at(blk_seg);
  }
  for (unsigned i = 0; i < PKT_BLK_SLOTS; i++) blk[i] = 0;
  blk_put(blk, 0, __dosnet_pktstub, stub);

  /* access_type: class 1 (Ethernet), any type, interface 0, all frames
   * (type length 0), receiver at blk_seg:0. */
  struct pd_regs r = {0};
  r.ax = 0x0201;
  r.bx = 0xffff;
  r.dx = 0;
  r.cx = 0;
  r.ds = blk_seg;
  r.si = PKT_BLK_SLOTS;
  r.es = blk_seg;
  r.di = 0;
  pd_int(vec, &r);
  if (r.cf) return -1;
  pd_handle = r.ax;
  pd_vector = vec;

  /* get_address */
  r = (struct pd_regs){0};
  r.ax = 0x0600;
  r.bx = pd_handle;
  r.cx = 6;
  r.es = blk_seg;
  r.di = PKT_BLK_TX;
  pd_int(vec, &r);
  if (r.cf) {
    pktdrv_close();
    return -1;
  }
  blk_get(pd_mac, blk, PKT_BLK_TX, 6);
  return 0;
}

/* Releases the handle of the packet driver. */
void pktdrv_close(void) {
  if (!pd_vector) return;
  struct pd_regs r = {0};
  r.ax = 0x0300; /* release_type */
  r.bx = pd_handle;
  pd_int(pd_vector, &r);
  pd_vector = 0;
}

int pktdrv_vector(void) { return pd_vector; }

const uint8_t *pktdrv_mac(void) { return pd_mac; }

/* Sends one Ethernet frame; gives 0, or -1 on an error. */
int pktdrv_send(const void *frame, unsigned len) {
  if (!pd_vector || len > PKT_MAX_FRAME) return -1;
  /* A short frame is padded to the Ethernet minimum of 60 bytes. */
  blk_put(blk, PKT_BLK_TX, frame, len);
  for (; len < 60; len++) blk[PKT_BLK_TX + len] = 0;
  struct pd_regs r = {0};
  r.ax = 0x0400; /* send_pkt */
  r.cx = (uint16_t)len;
  r.ds = blk_seg;
  r.si = PKT_BLK_TX;
  pd_int(pd_vector, &r);
  return r.cf ? -1 : 0;
}

/* Copies the oldest received frame to BUF; gives its length, or 0. */
unsigned pktdrv_receive(void *buf) {
  if (!blk) return 0;
  uint16_t tail = blk_word(PKT_BLK_TAIL);
  if (tail == blk_word(PKT_BLK_HEAD)) return 0;
  unsigned len = blk_word(PKT_BLK_LENS + 2 * tail);
  blk_get(buf, blk, PKT_BLK_SLOTS + tail * PKT_SLOT_SIZE, len);
  blk_set_word(PKT_BLK_TAIL, (uint16_t)((tail + 1) & (PKT_NSLOTS - 1)));
  return len;
}

unsigned pktdrv_drops(void) { return blk ? blk_word(PKT_BLK_DROPS) : 0; }
