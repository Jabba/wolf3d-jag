/* 68000 exception and interrupt entry points.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Exceptions push their vector number and go to a common handler that saves
 * all registers and calls jag_crash() (C, never returns). Tom's interrupt
 * (all sources: video, Jerry timer, ...) arrives at vector 64 ($100). */

	.text

	.globl	jag_irq_entry
jag_irq_entry:
	movem.l	%d0-%d1/%a0-%a1,-(%sp)		/* C scratch registers */
	jsr	jag_irq
	movem.l	(%sp)+,%d0-%d1/%a0-%a1
	rte

	.macro	EXC num
	.globl	jag_exc_\num
jag_exc_\num:
	move.w	#\num,jag_crash_vector
	bra	jag_exc_common
	.endm

	EXC 2		/* bus error */
	EXC 3		/* address error */
	EXC 4		/* illegal instruction */
	EXC 5		/* divide by zero */
	EXC 6		/* CHK */
	EXC 7		/* TRAPV */
	EXC 8		/* privilege violation */
	EXC 9		/* trace */
	EXC 10		/* line A */
	EXC 11		/* line F */
	EXC 24		/* spurious interrupt */
	EXC 0		/* anything else */

jag_exc_common:
	move.w	#0x2700,%sr
	movem.l	%d0-%d7/%a0-%a7,jag_crash_regs	/* a7 = sp at the exception */
	move.l	%sp,-(%sp)			/* arg: exception stack frame */
	jsr	jag_crash
1:	bra.s	1b

	.bss
	.balign	4
	.globl	jag_crash_regs
	.globl	jag_crash_vector
jag_crash_regs:		.space	64
jag_crash_vector:	.space	2
