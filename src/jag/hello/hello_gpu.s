; Step 01 smoke test, GPU part: write the background colour from the GPU.
; Assembled with rmac -fe; copied by the 68000 into GPU RAM at $F03000.
; SPDX-License-Identifier: GPL-2.0-or-later

	.68000
	.data
	.long
	.globl	hello_gpu
	.globl	hello_gpu_end
hello_gpu:
	.gpu
	.org	$F03000
gpu_start:
	movei	#$F00058,r0		; BG
	movei	#$F800,r1		; RGB16 red
	storew	r1,(r0)
	movei	#gpu_idle,r2
gpu_idle:
	jump	T,(r2)
	nop
	.68000
	.data
	.long
hello_gpu_end:
