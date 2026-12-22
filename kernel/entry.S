/*
 * The INT 2Fh entry of the kernel (tiny model: CS = DS = SS of the
 * kernel). A call with AH = KERNEL_MUX saves the registers of the caller
 * on the caller's stack (struct frame in proc.h), saves SS:SP in
 * cur_ss:cur_sp, moves to the kernel stack and calls kernel_dispatch().
 * The dispatcher can change cur_ss:cur_sp to another process; the entry
 * then restores the registers from that frame and returns to it. Other
 * calls go to the previous handler.
 *
 * The kernel stack is not reentrant: the kernel calls never nest.
 */
#include "kernel.h"

	.text
	.globl	_mux_entry
_mux_entry:
	cmpb	$KERNEL_MUX, %ah
	je	1f
	ljmpw	*%cs:_old_mux
1:
	pushw	%ax
	pushw	%cx
	pushw	%dx
	pushw	%bx
	pushw	%bp
	pushw	%si
	pushw	%di
	pushw	%ds
	pushw	%es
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
	call	_kernel_dispatch
	movw	_cur_ss, %ss
	movw	_cur_sp, %sp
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
