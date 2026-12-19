/* pktstub.S - the receiver of the packet driver, as 16-bit real-mode
 * code that the library copies to the start of a block of DOS memory
 * (pktdrv.c). The packet driver calls it with a far call, also from its
 * interrupt handler, on both DOS targets: the 32-bit program does not
 * leave protected mode for it. The code uses only CS-relative addresses
 * in the block, so it works at any segment.
 *
 * The block (offsets from its start; see pktdrv.h):
 *
 *   0x000  this code
 *   0x060  head: the slot the next packet goes in
 *   0x062  tail: the next slot the library takes (the library writes it)
 *   0x064  the lengths of the 8 slots
 *   0x074  the count of packets dropped (no free slot, or too long)
 *   0x100  8 slots of 0x600 bytes
 *
 * First call: AX = 0, BX = the handle, CX = the length. The receiver
 * gives ES:DI = a buffer for the packet, or 0:0 to drop it. Second call:
 * AX = 1, DS:SI = the buffer, now with the packet.
 *
 * Copyright (C) clang-retro contributors.
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception */

#define HEAD  0x60
#define TAIL  0x62
#define LENS  0x64
#define DROPS 0x74
#define SLOTS 0x100
#define SLOT_SIZE 0x600

/* C names have a leading underscore on the 16-bit target only. */
#ifdef __I86__
#define SYM(x) _##x
#else
#define SYM(x) x
	.code16
#endif
	.section .rodata
	.globl	SYM(__dosnet_pktstub)
	.globl	SYM(__dosnet_pktstub_end)
SYM(__dosnet_pktstub):
	testw	%ax, %ax
	jnz	3f
	/* First call: take the slot at head if the slot after it is not
	 * the tail. */
	cmpw	$SLOT_SIZE, %cx
	ja	2f
	pushw	%bx
	movw	%cs:HEAD, %bx
	movw	%bx, %di
	incw	%di
	andw	$7, %di
	cmpw	%cs:TAIL, %di
	je	1f
	shlw	%bx
	movw	%cx, %cs:LENS(%bx)
	shrw	%bx
	/* DI = SLOTS + head * 0x600 = SLOTS + head * 0x200 + head * 0x400 */
	movb	%bl, %ah
	xorb	%al, %al
	shlw	%ax
	movw	%ax, %di
	shlw	%ax
	addw	%ax, %di
	addw	$SLOTS, %di
	pushw	%cs
	popw	%es
	popw	%bx
	lretw
1:	popw	%bx
2:	incw	%cs:DROPS
	xorw	%di, %di
	movw	%di, %es
	lretw
	/* Second call: the slot at head is full; move head on. */
3:	pushw	%ax
	movw	%cs:HEAD, %ax
	incw	%ax
	andw	$7, %ax
	movw	%ax, %cs:HEAD
	popw	%ax
	lretw
SYM(__dosnet_pktstub_end):
