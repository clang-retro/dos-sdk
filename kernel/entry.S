/*
 * The interrupt entries of the kernel (tiny model: CS = DS = SS of the
 * kernel).
 *
 * mux_entry (INT 2Fh): a call with AH = KERNEL_MUX saves the registers
 * of the caller on the caller's stack (struct frame in proc.h), saves
 * SS:SP in cur_ss:cur_sp, moves to the kernel stack and calls
 * kernel_dispatch(). Other calls go to the previous handler.
 *
 * timer_entry (IRQ 0): calls the previous handler, which updates the
 * BIOS clock and sends the end of interrupt, and counts the tick. Then,
 * when the kernel does not run, it saves the frame in the same way and
 * calls proc_tick().
 *
 * The C function can change cur_ss:cur_sp to another process; the entry
 * then restores the registers from that frame and returns to it. Both
 * entries make the same frame, so a process that stopped in one entry
 * can continue through the other.
 *
 * The kernel stack is not reentrant. in_kernel is 1 while C code of the
 * kernel runs; then a timer tick only counts.
 */
#include "kernel.h"

/* Saves the registers of the interrupted code (struct frame) and moves
   to the kernel stack. */
.macro	ENTER
	pushw	%ax
	pushw	%cx
	pushw	%dx
	pushw	%bx
	pushw	%bp
	pushw	%si
	pushw	%di
	pushw	%ds
	pushw	%es
	movb	$1, %cs:_in_kernel
	movw	%ss, %cs:_cur_ss
	movw	%sp, %cs:_cur_sp
	movw	%cs, %ax
	movw	%ax, %ds
	movw	%ax, %es
	/* A load of SS stops the interrupts until the next instruction
	   ends, so no interrupt sees SS without SP. */
	movw	%ax, %ss
	movw	$(_kernel_stack + KERNEL_STACK_SIZE), %sp
	cld
.endm

/* Moves to the frame in cur_ss:cur_sp, restores its registers and
   returns to it. */
.macro	LEAVE
	cli
	movw	_cur_ss, %ss
	movw	_cur_sp, %sp
	movb	$0, %cs:_in_kernel
	popw	%es
	popw	%ds
	popw	%di
	popw	%si
	popw	%bp
	popw	%bx
	popw	%dx
	popw	%cx
	popw	%ax
	iretw
.endm

	.text
	.globl	_mux_entry
_mux_entry:
	cmpb	$KERNEL_MUX, %ah
	je	1f
	ljmpw	*%cs:_old_mux
1:
	ENTER
	call	_kernel_dispatch
	LEAVE

	.globl	_timer_entry
_timer_entry:
	/* The previous handler returns with IRET, as for an interrupt. */
	pushfw
	lcallw	*%cs:_old_timer
	addw	$1, %cs:_ticks
	adcw	$0, %cs:_ticks+2
	cmpb	$0, %cs:_in_kernel
	je	1f
	iretw
1:
	ENTER
	/* Let the next ticks count while the kernel copies the images. */
	sti
	call	_proc_tick
	LEAVE

	.data
	.globl	_in_kernel
_in_kernel:
	.byte	0
