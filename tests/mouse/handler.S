/*
 * The event handler of MTEST (tiny model: CS = DS). The driver calls it
 * with a far call: AX = events, BX = buttons (BH = wheel), CX = X,
 * DX = Y, SI and DI = mickey counters. It counts the calls and keeps the
 * registers, an OR of all event bits and the sum of the wheel steps
 * without their sign.
 */
	.text
	.globl	_test_handler
_test_handler:
	pushw	%ds
	pushw	%cs
	popw	%ds
	addw	$1, _h_calls
	orw	%ax, _h_events
	movw	%ax, _h_ax
	movw	%bx, _h_bx
	movw	%cx, _h_cx
	movw	%dx, _h_dx
	movw	%si, _h_si
	movw	%di, _h_di
	testw	$0x80, %ax
	jz	1f
	movb	%bh, %al
	cbtw
	testw	%ax, %ax
	jns	2f
	negw	%ax
2:
	addw	%ax, _h_wheel
1:
	popw	%ds
	lretw

	.data
	.globl	_h_calls, _h_events, _h_ax, _h_bx, _h_cx, _h_dx, _h_si, _h_di
	.globl	_h_wheel
_h_calls:	.word 0
_h_events:	.word 0
_h_ax:	.word 0
_h_bx:	.word 0
_h_cx:	.word 0
_h_dx:	.word 0
_h_si:	.word 0
_h_di:	.word 0
_h_wheel:	.word 0
