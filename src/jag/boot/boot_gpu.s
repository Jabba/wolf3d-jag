; Step 06 GPU round-trip test: wait for a command in the mailbox, write
; arg[0] + 1 to the result field and clear the command, forever.
; Mailbox address: last longword of GPU RAM ($F03FFC), set by jag_gpu_run.
; SPDX-License-Identifier: GPL-2.0-or-later

	.68000
	.data
	.long
	.globl	boot_gpu
	.globl	boot_gpu_end
boot_gpu:
	.gpu
	.org	$F03000
gstart:
	movei	#$F03FFC,r0
	load	(r0),r14		; r14 = mailbox: cmd, arg[6], result
	movei	#wait,r2
	movei	#28,r3			; offset of result
	move	r14,r4
	add	r3,r4			; r4 = &result
	moveq	#4,r5
	move	r14,r6
	add	r5,r6			; r6 = &arg[0]
	moveq	#0,r7
wait:
	load	(r14),r1		; cmd
	cmpq	#0,r1
	jump	EQ,(r2)			; no command: keep polling
	nop
	load	(r6),r8			; arg[0]
	addq	#1,r8
	store	r8,(r4)			; result = arg[0] + 1
	store	r7,(r14)		; cmd = 0: done
	jump	T,(r2)
	nop
	.68000
	.data
	.long
boot_gpu_end:
