/* 68000 startup for cartridge ROM images.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The boot ROM jumps to the address stored at $800404 (see the header in
 * rom.ld). We mask interrupts, stop the GPU/DSP and Tom/Jerry interrupt
 * sources, set the stack to the top of DRAM, copy .data from ROM to RAM,
 * clear .bss and call main(). Video, interrupts and the timer are set up in
 * C (jag_init). */

	.section .text.start,"ax"
	.globl	_start
_start:
	move.w	#0x2700,%sr		/* mask all 68000 interrupts */
	lea	__stack_top,%sp
	clr.w	0xF000E0		/* INT1: no Tom interrupts */
	move.w	#0xFF00,0xF10020	/* J_INT: clear pending, disable all */
	clr.l	0xF02114		/* G_CTRL: stop GPU */
	clr.l	0xF1A114		/* D_CTRL: stop DSP */

	/* copy .data (8-byte multiple, enforced by the linker script) */
	lea	__data_load,%a0
	lea	__data_start,%a1
	lea	__data_end,%a2
1:	cmp.l	%a2,%a1
	bcc.s	2f
	move.l	(%a0)+,(%a1)+
	bra.s	1b

	/* clear .bss */
2:	lea	__bss_start,%a1
	lea	__bss_end,%a2
3:	cmp.l	%a2,%a1
	bcc.s	4f
	clr.l	(%a1)+
	bra.s	3b

4:	clr.l	-(%sp)			/* argv = NULL */
	clr.l	-(%sp)			/* argc = 0 */
	jsr	main
5:	bra.s	5b			/* main must not return */
