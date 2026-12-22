/*
 * The memory images of the processes. All the processes of a session use
 * the same addresses: the image of a process is the DOS memory from the
 * memory control block (MCB) of the first process up to the end of the
 * last block in use, with the MCB after it. The kernel keeps the image of
 * each process that does not run in an XMS block, and copies images in
 * and out with XMS function 0Bh (move).
 *
 * Each process has its own copy of the MCB chain in that range, so a
 * child can allocate and free DOS memory as it wants.
 */
#include <dos.h>
#include <stdint.h>

#include "proc.h"

/* The XMS driver: its entry point, or a null pointer when there is none. */
static void(__far *xms_entry)(void);

/* The parameter block of XMS function 0Bh. A handle of 0 means
 * conventional memory, and its offset is then a segment:offset pair. */
struct xms_move {
  uint32_t length;
  uint16_t src_handle;
  uint32_t src_offset;
  uint16_t dst_handle;
  uint32_t dst_offset;
} __attribute__((packed));

/*
 * Calls the XMS driver.
 *
 *   ax  AH = the function, AL = 0
 *   dx  DX for the function
 *   bx  BX for the function; on return, BX of the driver
 *   si  DS:SI for the function (a move block)
 *
 * Returns AX of the driver: 1 for success, with DX in *dx.
 */
static uint16_t xms(uint16_t ax, uint16_t *dx, uint16_t *bx, void *si) {
  __asm__ volatile("lcallw *%[entry]"
                   : "+a"(ax), "+d"(*dx), "+b"(*bx)
                   : "S"(si), [entry] "m"(xms_entry)
                   : "cx", "memory");
  return ax;
}

/*
 * Finds the XMS driver (INT 2Fh AX=4300h and 4310h).
 *
 * Returns 1 when there is an XMS driver, else 0.
 */
int xms_init(void) {
  union REGS r;
  struct SREGS s;
  r.x.ax = 0x4300;
  int86(0x2f, &r, &r);
  if (r.h.al != 0x80)
    return 0;
  r.x.ax = 0x4310;
  segread(&s);
  int86x(0x2f, &r, &r, &s);
  xms_entry = (void(__far *)(void))MK_FP(s.es, r.x.bx);
  return 1;
}

/*
 * Finds the size of the image that starts at the MCB at segment BASE: up
 * to the end of the last block in use, with the MCB after that block.
 *
 * Returns the size in paragraphs.
 */
uint16_t image_paras(uint16_t base) {
  uint16_t seg = base, end = base + 1;
  int at_last = 0; /* the last block in use is the last block of all */
  for (;;) {
    char sig = *(char __far *)MK_FP(seg, 0);
    uint16_t owner = *(uint16_t __far *)MK_FP(seg, 1);
    uint16_t size = *(uint16_t __far *)MK_FP(seg, 3);
    uint16_t next = seg + 1 + size;
    if (owner != 0) {
      end = next;
      at_last = sig != 'M';
    }
    if (sig != 'M' || next >= 0xa000)
      break;
    seg = next;
  }
  /* The MCB that follows the last block in use, when there is one. */
  if (!at_last)
    end++;
  return end - base;
}

/*
 * Copies LENGTH bytes between conventional memory and an XMS block.
 *
 *   handle   the XMS handle
 *   offset   the byte offset in the XMS block
 *   conv     the conventional memory, as segment:offset
 *   to_xms   1 to copy into the XMS block, 0 to copy out of it
 *
 * Returns 1 for success.
 */
static int move(uint16_t handle, uint32_t offset, uint32_t conv,
                uint32_t length, int to_xms) {
  struct xms_move m;
  m.length = (length + 1) & ~1ul;
  if (to_xms) {
    m.src_handle = 0;
    m.src_offset = conv;
    m.dst_handle = handle;
    m.dst_offset = offset;
  } else {
    m.src_handle = handle;
    m.src_offset = offset;
    m.dst_handle = 0;
    m.dst_offset = conv;
  }
  uint16_t dx = 0, bx = 0;
  return xms(0x0b00, &dx, &bx, &m) == 1;
}

/*
 * Copies the image in memory, which starts at the MCB at segment BASE,
 * into the XMS block of process P. Makes the block larger when needed.
 *
 * Returns 0, KERNEL_ENOXMS or KERNEL_ENOMEM.
 */
int image_save(struct proc *p, uint16_t base) {
  if (!xms_entry)
    return KERNEL_ENOXMS;
  uint16_t paras = image_paras(base);
  uint16_t kb = (paras + 63) / 64;
  if (p->xms && p->xms_kb < kb)
    image_free(p);
  if (!p->xms) {
    uint16_t dx = kb, bx = 0;
    if (xms(0x0900, &dx, &bx, 0) != 1)
      return KERNEL_ENOMEM;
    p->xms = dx;
    p->xms_kb = kb;
  }
  if (!move(p->xms, 0, (uint32_t)base << 16, (uint32_t)paras * 16, 1))
    return KERNEL_ENOMEM;
  p->paras = paras;
  return 0;
}

/*
 * Copies the image of process P from its XMS block into memory, at the
 * MCB at segment BASE.
 */
void image_load(const struct proc *p, uint16_t base) {
  move(p->xms, 0, (uint32_t)base << 16, (uint32_t)p->paras * 16, 0);
}

/*
 * Frees the XMS block of process P.
 */
void image_free(struct proc *p) {
  if (p->xms) {
    uint16_t dx = p->xms, bx = 0;
    xms(0x0a00, &dx, &bx, 0);
  }
  p->xms = 0;
  p->xms_kb = 0;
  p->paras = 0;
}

/*
 * Copies LEN bytes between SEG:OFF of the image of process P, which is
 * not in memory, and BUF. The image starts at the MCB at segment BASE.
 * A write reads the even-aligned bytes around the change first, because
 * an XMS move copies an even number of bytes.
 *
 * Returns 1 for success, 0 when the bytes are not in the image.
 */
static int image_io(const struct proc *p, uint16_t base, uint16_t seg,
                    uint16_t off, void *buf, uint16_t len, int write) {
  uint32_t at = ((uint32_t)seg << 4) + off, start = (uint32_t)base << 4;
  if (!p->xms || at < start || at + len > start + (uint32_t)p->paras * 16)
    return 0;
  /* Start on an even byte. */
  uint32_t delta = at - start;
  uint16_t skew = delta & 1;
  uint8_t tmp[258];
  if (len + skew > sizeof tmp)
    return 0;
  uint16_t ds;
  __asm__("movw %%ds, %0" : "=r"(ds));
  uint32_t conv = ((uint32_t)ds << 16) | (uint16_t)tmp;
  if (!move(p->xms, delta - skew, conv, len + skew, 0))
    return 0;
  if (!write) {
    for (uint16_t i = 0; i < len; i++)
      ((uint8_t *)buf)[i] = tmp[i + skew];
    return 1;
  }
  for (uint16_t i = 0; i < len; i++)
    tmp[i + skew] = ((const uint8_t *)buf)[i];
  return move(p->xms, delta - skew, conv, len + skew, 1);
}

/*
 * Reads LEN bytes at SEG:OFF of the image of process P, which is not in
 * memory, into BUF. The image starts at the MCB at segment BASE.
 *
 * Returns 1 for success, 0 when the bytes are not in the image.
 */
int image_read(const struct proc *p, uint16_t base, uint16_t seg,
               uint16_t off, void *buf, uint16_t len) {
  return image_io(p, base, seg, off, buf, len, 0);
}

/*
 * Writes LEN bytes from BUF to SEG:OFF of the image of process P, which
 * is not in memory. The image starts at the MCB at segment BASE.
 *
 * Returns 1 for success, 0 when the bytes are not in the image.
 */
int image_write(const struct proc *p, uint16_t base, uint16_t seg,
                uint16_t off, const void *buf, uint16_t len) {
  return image_io(p, base, seg, off, (void *)buf, len, 1);
}
