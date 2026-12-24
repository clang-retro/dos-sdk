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
 *
 * After the image, the XMS block keeps the context of the process: the
 * state of the 8087 (when there is one) and the DOS swappable data area
 * (SDA). With its own SDA, a process can stop in DOS, when DOS waits for
 * a key and calls INT 28h, and the other processes can use DOS.
 */
#include <dos.h>
#include <stdint.h>

#include "proc.h"

/* The XMS driver: its entry point, or a null pointer when there is none. */
static void(__far *xms_entry)(void);

/* The bytes that FSAVE writes in real mode, made even for XMS. */
enum { FPU_SIZE = 94 };

/* There is an 8087, and the buffer of its state. */
static uint8_t has_fpu;
static uint8_t fpu_buf[FPU_SIZE];

/* The DOS swappable data area, and the bytes after its two flags (the
 * critical error flag and InDOS) that the kernel swaps; sda_len is 0 when
 * the kernel does not swap it. */
static volatile uint8_t __far *sda;
static uint16_t sda_len;

/* The largest SDA that the kernel swaps. MS-DOS 3.3 to 6.22 and FreeDOS
 * use less than 2 KiB. */
enum { SDA_MAX = 0x1000 };

/* Returns the bytes of context after each image. */
static uint16_t ctx_size(void) { return (has_fpu ? FPU_SIZE : 0) + sda_len; }

static int move(uint16_t handle, uint32_t offset, uint32_t conv,
                uint32_t length, int to_xms);

/* Returns the address of the SDA after its two flags, as a
 * segment:offset pair for an XMS move. */
static uint32_t sda_addr(void) {
  return ((uint32_t)FP_SEG(sda) << 16) | (uint16_t)(FP_OFF(sda) + 2);
}

/* Returns the conventional address of P in the kernel's data, as a
 * segment:offset pair for an XMS move. */
static uint32_t near_addr(const void *p) {
  uint16_t ds;
  __asm__("movw %%ds, %0" : "=r"(ds));
  return ((uint32_t)ds << 16) | (uint16_t)p;
}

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
 * Finds the 8087 and the DOS swappable data area (INT 21h 5D06h). Call it
 * once, when the kernel loads.
 *
 *   dos  the DOS version: major in the high byte, minor in the low byte
 */
void ctx_init(uint16_t dos) {
  /* Without an 8087, FNINIT and FNSTSW do nothing. */
  uint16_t sw = 0x5a5a;
  __asm__ volatile("fninit\n\tfnstsw %0" : "+m"(sw));
  has_fpu = (sw & 0xff) == 0;
  /* DOS 4.x has more than one area (INT 21h 5D0Bh): the kernel does not
   * swap it there. DOS 3.0 has no SDA function. */
  if (dos < 0x030a || (dos >> 8) == 4)
    return;
  union REGS r;
  struct SREGS s;
  r.x.ax = 0x5d06;
  segread(&s);
  int86x(0x21, &r, &r, &s);
  if (r.x.cflag || r.x.cx < 0x18 || r.x.cx > SDA_MAX)
    return;
  sda = MK_FP(s.ds, r.x.si);
  sda_len = (r.x.cx - 1) & ~1u;
}

/* Returns 1 when the kernel swaps the SDA, so a process can stop in DOS. */
int ctx_sda(void) { return sda_len != 0; }

/*
 * Marks DOS busy (InDOS) while the kernel changes the SDA, so a resident
 * program does not call DOS then. ctx_load sets the flag of the next
 * process.
 */
void ctx_busy(void) {
  if (sda_len)
    sda[1]++;
}

/*
 * Copies the context of the running process (the 8087 state and the SDA)
 * into the XMS block of process P, at byte AT. The 8087 state does not
 * change.
 *
 * Returns 1 for success.
 */
static int ctx_save(struct proc *p, uint32_t at) {
  if (has_fpu) {
    /* FSAVE also resets the 8087: load the state again. */
    __asm__ volatile("fsave %0\n\tfwait\n\tfrstor %0" : "+m"(fpu_buf));
    if (!move(p->xms, at, near_addr(fpu_buf), FPU_SIZE, 1))
      return 0;
    at += FPU_SIZE;
  }
  if (sda_len) {
    p->dos_flags[0] = sda[0];
    p->dos_flags[1] = sda[1];
    if (!move(p->xms, at, sda_addr(), sda_len, 1))
      return 0;
  }
  return 1;
}

/*
 * Sets the context of process P (see ctx_save) from its XMS block. Call
 * it after image_load and after the last DOS call of the switch.
 */
void ctx_load(const struct proc *p) {
  uint32_t at = (uint32_t)p->paras * 16;
  if (has_fpu) {
    move(p->xms, at, near_addr(fpu_buf), FPU_SIZE, 0);
    __asm__ volatile("frstor %0" : : "m"(fpu_buf));
    at += FPU_SIZE;
  }
  if (sda_len) {
    move(p->xms, at, sda_addr(), sda_len, 0);
    /* The flags last, with interrupts off: from now DOS has the state of
     * process P. */
    uint16_t flags;
    __asm__ volatile("pushfw\n\tcli\n\tpopw %0" : "=r"(flags));
    sda[0] = p->dos_flags[0];
    sda[1] = p->dos_flags[1];
    __asm__ volatile("pushw %0\n\tpopfw" : : "r"(flags) : "cc");
  }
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
 * and the context of the running process (ctx_save) into the XMS block
 * of process P. Makes the block larger when needed.
 *
 * Returns 0, KERNEL_ENOXMS or KERNEL_ENOMEM.
 */
int image_save(struct proc *p, uint16_t base) {
  if (!xms_entry)
    return KERNEL_ENOXMS;
  uint16_t paras = image_paras(base);
  uint16_t kb = (uint16_t)(((uint32_t)paras * 16 + ctx_size() + 1023) / 1024);
  if (p->xms && p->xms_kb < kb)
    image_free(p);
  if (!p->xms) {
    uint16_t dx = kb, bx = 0;
    if (xms(0x0900, &dx, &bx, 0) != 1)
      return KERNEL_ENOMEM;
    p->xms = dx;
    p->xms_kb = kb;
  }
  if (!move(p->xms, 0, (uint32_t)base << 16, (uint32_t)paras * 16, 1) ||
      !ctx_save(p, (uint32_t)paras * 16))
    return KERNEL_ENOMEM;
  p->paras = paras;
  return 0;
}

/*
 * Copies the image of process P from its XMS block into memory, at the
 * MCB at segment BASE. ctx_load sets its context.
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
  uint32_t conv = near_addr(tmp);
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
