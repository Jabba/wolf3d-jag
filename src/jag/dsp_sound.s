; dsp_sound.s: sound effect mixer on Jerry's DSP - the Jaguar version of
; plat_sfx_*() (src/host/plat_sdl.c mixes the same way on the host).
;
; The I2S interface runs at 20774 Hz (SCLK = 19: 26.59 MHz / (64 * 20)), about
; 3x the 7042 Hz of Wolfenstein's sounds and the music, which are linearly
; interpolated (a 7 kHz output with no smoothing sounds harsh), and interrupts
; the DSP once per stereo sample. The interrupt mixes PLAT_SFX_CHANNELS (5) channels of unsigned
; 8-bit PCM (read from ROM or RAM) with left/right volumes 0..15 and writes
; the DACs. The DSP's main program only idles, so the interrupt may use all
; registers except r30/r31.
;
; Channel table at DSP_CHANNELS ($F1BF00), written by the 68000 (32-bit
; accesses, src/jag/plat_jag.c); per channel 6 longwords:
;   +0 base   PCM start address; bit 31 set: signed 16-bit samples (AdLib
;             effects), else unsigned 8-bit
;   +1 pos    position, 16.16 samples
;   +2 step   16.16 samples per output sample
;   +3 len    length in samples; 0 = idle (the mixer clears it at the end)
;   +4 lvol   0..15
;   +5 rvol   0..15
; The 68000 arms a channel by writing len last.
;
; Music at DSP_MUSIC ($F1BF80), 6 longwords: IMA ADPCM, mono, one sample per
; output sample (4 bits, high nibble first), looping:
;   +0 base   ADPCM start address
;   +1 pos    sample index
;   +2 len    length in samples; 0 = off (armed last)
;   +3 pred   decoder predictor (-32768..32767)
;   +4 index  decoder step index (0..88)
;   +5 vol    0..16; added to the sums as pred * vol / 64 (the level that
;             tools/adlib2pcm renders keeps Wolf4SDL's music/sfx balance)
;   +6 phase  0..$FFFF, fraction between the previous and the current sample
;   +7 prev   the previous decoded sample (interpolated towards pred)
;
; SPDX-License-Identifier: GPL-2.0-or-later

	.68000
	.data
	.long
	.globl	dsp_sound
	.globl	dsp_sound_end
dsp_sound:
	.dsp
	.org	$F1B000

D_FLAGS		equ	$F1A100
SCLK		equ	$F1A150
SMODE		equ	$F1A154
R_DAC		equ	$F1A148		; (left and right are swapped on purpose)
L_DAC		equ	$F1A14C
CHANNELS	equ	$F1BF00
MUSIC		equ	$F1BF80
NCHANNELS	equ	5			; PLAT_SFX_CHANNELS

; vectors: 16 bytes each from the start of DSP RAM
	movei	#dsp_init,r0		; +$00: start (and CPU interrupt, unused)
	jump	T,(r0)
	nop
	nop
	nop
	nop
	movei	#i2s_isr,r30		; +$10: interrupt 1, I2S
	jump	T,(r30)
	nop

dsp_init:
	movei	#CHANNELS,r31		; interrupt stack grows down from the table
	movei	#SCLK,r0
	movei	#19,r1			; 20774 Hz
	store	r1,(r0)
	movei	#SMODE,r0
	moveq	#$15,r1			; INTERNAL | WSEN | FALLING
	store	r1,(r0)
	movei	#D_FLAGS,r0
	movei	#$20,r1			; I2S interrupt enable
	store	r1,(r0)
idle:
	jr	T,idle
	nop

; ---- one stereo sample --------------------------------------------------------
; r1 left sum, r2 right sum, r3 channels left, r14 channel, r8 128,
; r11 ch_loop, r12 ch_next
i2s_isr:
	movei	#D_FLAGS,r30
	load	(r30),r29
	bclr	#3,r29			; IMASK off when the flags are restored
	bset	#10,r29			; clear the I2S interrupt latch
	movei	#CHANNELS,r14
	moveq	#0,r1
	moveq	#0,r2
	moveq	#NCHANNELS,r3
	movei	#128,r8
	movei	#ch_loop,r11
	movei	#ch_next,r12
ch_loop:
	load	(r14+3),r4		; len
	cmpq	#0,r4
	jump	EQ,(r12)		; idle channel
	nop
	load	(r14+1),r5		; pos
	move	r5,r6
	shrq	#16,r6			; sample index
	cmp	r4,r6
	jr	MI,ch_play		; index < len
	nop
	moveq	#0,r4
	jump	T,(r12)
	store	r4,(r14+3)		; finished: len = 0 (in the delay slot)
ch_play:
	load	(r14),r7
	movei	#ch_16,r13
	btst	#31,r7
	jump	NE,(r13)		; 16-bit samples
	nop
	add	r6,r7
	loadb	(r7),r9			; s0, unsigned 8-bit
	addq	#1,r6
	move	r9,r10			; s1 = s0 at the last sample
	cmp	r4,r6
	jr	PL,ch_last		; index + 1 >= len
	nop
	addq	#1,r7
	loadb	(r7),r10		; s1
ch_last:
	sub	r9,r10			; s1 - s0
	move	r5,r7
	shlq	#16,r7
	shrq	#24,r7			; fraction, 8 bits
	imult	r7,r10
	sub	r8,r9			; -128..127
	shlq	#8,r9
	add	r10,r9			; interpolated, 8.8
	sharq	#4,r9			; -2048..2047 (sample * 16)
ch_mix:
	move	r9,r7
	move	r9,r10
	load	(r14+4),r9
	imult	r9,r10
	add	r10,r1			; left += sample * lvol
	load	(r14+5),r9
	imult	r9,r7
	add	r7,r2			; right += sample * rvol
	load	(r14+2),r9
	add	r9,r5
	store	r5,(r14+1)		; pos += step
ch_next:
	addq	#24,r14			; next channel
	subq	#1,r3
	jump	NE,(r11)
	nop

; ---- music: one IMA ADPCM sample (the decoder of tools/adlib2pcm) ------------
	movei	#MUSIC,r14
	movei	#mus_done,r12
	load	(r14+2),r4		; len
	cmpq	#0,r4
	jump	EQ,(r12)		; off
	nop
	load	(r14+6),r9		; phase += 7042 / 20774
	movei	#22216,r10
	add	r10,r9
	move	r9,r10
	shrq	#16,r10
	movei	#mus_mix,r12
	load	(r14+3),r6		; pred
	cmpq	#0,r10
	jump	EQ,(r12)		; no new sample yet
	store	r9,(r14+6)		; (delay slot)
	shlq	#16,r9
	shrq	#16,r9
	store	r9,(r14+6)		; phase -= 1
	store	r6,(r14+7)		; prev = pred
	load	(r14+1),r5		; pos
	load	(r14+3),r6		; pred
	load	(r14+4),r7		; index
	cmp	r4,r5
	jr	MI,mus_go		; pos < len
	nop
	moveq	#0,r5			; loop: from the start, decoder reset
	moveq	#0,r6
	moveq	#0,r7
mus_go:
	load	(r14),r9
	move	r5,r10
	shrq	#1,r10
	add	r10,r9
	loadb	(r9),r9			; two samples
	btst	#0,r5
	jr	NE,mus_low		; odd: low nibble
	nop
	shrq	#4,r9
mus_low:
	moveq	#15,r10
	and	r10,r9			; n
	movei	#ima_step,r10
	move	r7,r11
	shlq	#2,r11
	add	r11,r10
	load	(r10),r10		; step
	move	r10,r11
	shrq	#3,r11			; diff = step / 8
	btst	#2,r9
	jr	EQ,mus_b1
	nop
	add	r10,r11			; + step
mus_b1:
	shrq	#1,r10
	btst	#1,r9
	jr	EQ,mus_b2
	nop
	add	r10,r11			; + step / 2
mus_b2:
	shrq	#1,r10
	btst	#0,r9
	jr	EQ,mus_b3
	nop
	add	r10,r11			; + step / 4
mus_b3:
	btst	#3,r9
	jr	EQ,mus_b4
	nop
	neg	r11			; sign bit
mus_b4:
	add	r11,r6
	sat16s	r6			; pred = clamp(pred + diff)
	bclr	#3,r9
	shlq	#2,r9
	movei	#ima_index,r10
	add	r9,r10
	load	(r10),r10
	add	r10,r7			; index += ima_index[n & 7]
	jr	PL,mus_i0
	nop
	moveq	#0,r7
mus_i0:
	movei	#88,r10
	cmp	r10,r7
	jr	MI,mus_i1		; index < 88
	nop
	move	r10,r7
mus_i1:
	addq	#1,r5
	store	r5,(r14+1)
	store	r6,(r14+3)
	store	r7,(r14+4)
mus_mix:
	load	(r14+7),r10		; prev
	sub	r10,r6			; pred - prev
	sharq	#2,r6
	load	(r14+6),r9
	shrq	#1,r9			; phase, 15 bits
	imult	r9,r6
	sharq	#13,r6
	add	r10,r6			; prev + (pred - prev) * phase
	load	(r14+5),r10		; vol
	imult	r10,r6
	sharq	#2,r6			; pred * vol / 64, x16 like the effects
	add	r6,r1
	add	r6,r2
mus_done:
	sharq	#2,r1			; effects are sample * 16 * vol: x4 overall;
	sharq	#2,r2			; 5 channels at full volume can exceed 16 bits:
	sat16s	r1			; saturate
	sat16s	r2
	movei	#L_DAC,r0
	store	r1,(r0)
	movei	#R_DAC,r0
	store	r2,(r0)
	load	(r31),r28		; return from the interrupt
	addq	#2,r28
	addq	#4,r31
	jump	T,(r28)
	store	r29,(r30)		; restore the flags (in the delay slot)

; ---- a 16-bit channel (r6 index, r7 base | bit 31): sample * 16 to r9 --------
ch_16:
	bclr	#31,r7
	move	r6,r9
	shlq	#1,r9
	add	r9,r7
	loadw	(r7),r9
	shlq	#16,r9
	sharq	#16,r9			; s0
	addq	#1,r6
	move	r9,r10			; s1 = s0 at the last sample
	cmp	r4,r6
	jr	PL,ch_last16		; index + 1 >= len
	nop
	addq	#2,r7
	loadw	(r7),r10
	shlq	#16,r10
	sharq	#16,r10			; s1
ch_last16:
	sub	r9,r10
	sharq	#1,r10			; (s1 - s0) / 2
	move	r5,r7
	shlq	#16,r7
	shrq	#24,r7			; fraction, 8 bits
	imult	r7,r10
	sharq	#7,r10
	add	r10,r9			; interpolated
	sharq	#4,r9			; sample * 16, as the 8-bit path
	movei	#ch_mix,r13
	jump	T,(r13)
	nop

	.long
ima_step:
	dc.l	7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31
	dc.l	34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143
	dc.l	157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544
	dc.l	598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707
	dc.l	1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871
	dc.l	5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635
	dc.l	13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767
ima_index:
	dc.l	-1, -1, -1, -1, 2, 4, 6, 8

	.68000
	.data
	.long
dsp_sound_end:
