/*
 * The interrupt entries of the mouse driver (tiny model: CS = DS of the
 * driver).
 *
 * Each entry saves the registers of the caller on the caller's stack
 * (struct frame in driver.h), puts the address of that frame in
 * frame_ss:frame_sp and calls a C function on the driver stack. The C
 * code runs with interrupts off and never turns them on.
 *
 * When the caller already uses the driver stack (an event handler that
 * the driver called, which then calls INT 33h or is interrupted), the
 * entry stays on that stack. Otherwise it moves to stack_top: the top of
 * the driver stack, or the lowest point of the driver stack that is in
 * use while an event handler runs.
 *
 * int33_entry (INT 33h): calls int33_dispatch(), then the event handler
 *   when the call made events.
 * irq_entry (the mouse IRQ): calls irq_service(), which reads the device
 *   and sends the end of interrupt, then calls the event handler.
 * timer_entry (IRQ 0): calls the previous handler (the BIOS clock and the
 *   end of interrupt), then timer_tick() and the event handler.
 * video_entry (INT 10h): when the cursor is on the screen, or the call
 *   sets a video mode, video_pre() removes the cursor, the BIOS does the
 *   call, and video_post() puts the cursor back.
 */
#include "entry.h"

/* Saves the registers (struct frame), moves to the driver stack and
   sets DS = ES = CS. */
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
	movw	%ss, %ax
	movw	%sp, %dx
	movw	%cs, %bx
	cmpw	%ax, %bx
	je	1f
	/* A load of SS stops the interrupts until the next instruction
	   ends, so no interrupt sees SS without SP. */
	movw	%bx, %ss
	movw	%cs:_stack_top, %sp
1:
	pushw	%ax
	pushw	%dx
	movw	%bx, %ds
	movw	%bx, %es
	movw	%ax, _frame_ss
	movw	%dx, _frame_sp
	cld
.endm

/* Goes back to the caller's stack and restores its registers. */
.macro	RESTORE
	popw	%dx
	popw	%ax
	cli
	movw	%ax, %ss
	movw	%dx, %sp
	popw	%es
	popw	%ds
	popw	%di
	popw	%si
	popw	%bp
	popw	%bx
	popw	%dx
	popw	%cx
	popw	%ax
.endm

/* Calls the event handlers while user_prepare() gives a call. The
   handler runs on the driver stack with interrupts on; an entry that
   interrupts it uses the stack below the current SP. */
.macro	CALL_USER
2:
	cmpb	$0, _in_user
	jne	3f
	call	_user_prepare
	testw	%ax, %ax
	jz	3f
	movb	$1, _in_user
	pushw	_stack_top
	movw	%sp, _stack_top
	movw	_uc_ax, %ax
	movw	_uc_bx, %bx
	movw	_uc_cx, %cx
	movw	_uc_dx, %dx
	movw	_uc_si, %si
	movw	_uc_di, %di
	sti
	lcallw	*_uc_fn
	cli
	cld
	movw	%cs, %ax
	movw	%ax, %ds
	movw	%ax, %es
	popw	_stack_top
	movb	$0, _in_user
	jmp	2b
3:
.endm

	.text
	.globl	_int33_entry
_int33_entry:
	ENTER
	call	_int33_dispatch
	CALL_USER
	RESTORE
	iretw

	.globl	_irq_entry
_irq_entry:
	ENTER
	call	_irq_service
	CALL_USER
	RESTORE
	iretw

	.globl	_timer_entry
_timer_entry:
	/* The previous handler returns with IRET, as for an interrupt. */
	pushfw
	lcallw	*%cs:_old_timer
	ENTER
	call	_timer_tick
	CALL_USER
	RESTORE
	iretw

	.globl	_video_entry
_video_entry:
	cmpb	$0, %cs:_cursor_drawn
	jne	1f
	cmpb	$0x00, %ah
	je	1f
	cmpb	$0x11, %ah
	je	1f
	cmpw	$0x4f02, %ax
	je	1f
	ljmpw	*%cs:_old_video
1:
	ENTER
	call	_video_pre
	RESTORE
	pushfw
	lcallw	*%cs:_old_video
	ENTER
	call	_video_post
	RESTORE
	iretw

	.data
	.globl	_stack_top
_stack_top:
	.word	_drv_stack + DRV_STACK_SIZE
	.globl	_in_user
_in_user:
	.byte	0
