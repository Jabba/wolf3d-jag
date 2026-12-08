; gpu_walls.s: GPU renderer for the 3D view - JRISC versions of
; plat_draw_walls() and plat_draw_shapes() in src/host/plat_walls.c and of
; plat_raycast_c() in src/host/plat_raycast.c, which are the reference: the
; output must be identical.
;
; Runs from GPU RAM, waiting for commands in the mailbox (src/jag/jag.h):
;   cmd    = 1: wall columns, 3: raycast, 4: scaled shapes (see below),
;            5: textured floor/ceiling (gpu_floor, loaded over the raycast)
;   arg[0] = column table (walls: x, src, h - longwords)
;   arg[1] = number of columns
;   arg[2] = vbuf (top left of the view)
;   arg[3] = pitch
;   arg[4] = viewheight
; Clears cmd when done.
;
; SPDX-License-Identifier: GPL-2.0-or-later

	.68000
	.data
	.phrase				; 8-byte aligned: the Blitter copies parts of it
	.globl	gpu_walls
	.globl	gpu_walls_end
	.globl	gpu_floor
	.globl	gpu_floor_end
	.globl	ray_start
	.globl	fl_wh_end
gpu_walls:
	.gpu
	.org	$F03000

; registers
;  r0, r1  scratch          r14  mailbox
;  r2  table pointer         r3   columns left
;  r4  vbuf                  r5   pitch
;  r6  viewheight            r7   viewheight / 2
;  r8  x                     r9   src
;  r10 ywcount               r11  yd
;  r12 yoffs                 r13  yendoffs
;  r15 yw                    r16  colour
;  r17 32 (TEXTURESIZE/2)    r18  63 (TEXTURESIZE-1)
;  r20.. jump targets

gpu_start:
	movei	#$F0211C,r0		; G_DIVCTRL: integer division
	moveq	#0,r1
	store	r1,(r0)
	movei	#$F03FFC,r0
	load	(r0),r14
	movei	#wait,r20
	movei	#col_loop,r21
	movei	#clip_loop,r22
	movei	#draw_loop,r23
	movei	#next_col,r24
	movei	#done,r25
	movei	#clip_done,r26
	movei	#draw_done,r27

wait:					; idle: tell the 68000 (CPU interrupt,
	movei	#$F02114,r1		; G_CTRL: GPUGO | CPUINT; it may sleep
	moveq	#3,r0			; in plat_gpu_sync)
	store	r0,(r1)
wait_poll:
	moveq	#31,r0			; pause between mailbox reads: keep
wait_pause:				; the bus free for the 68000 and the
	subq	#1,r0			; Blitter
	jr	NE,wait_pause
	nop
	load	(r14),r0		; cmd
	cmpq	#0,r0
	jr	EQ,wait_poll
	nop
	load	(r14+1),r2		; table
	load	(r14+2),r3		; count
	load	(r14+3),r4		; vbuf
	load	(r14+4),r5		; pitch
	load	(r14+5),r6		; viewheight
	cmpq	#5,r0
	movei	#ray_start,r31
	jump	EQ,(r31)		; cmd 5: floor/ceiling (overlay, see gpu_floor)
	nop
	cmpq	#4,r0
	movei	#s4_start,r31
	jump	EQ,(r31)		; cmd 4: scaled shapes
	nop
	cmpq	#3,r0
	movei	#ray_start,r31
	jump	EQ,(r31)		; cmd 3: raycast
	nop
	move	r6,r7
	shrq	#1,r7			; viewheight / 2
	moveq	#16,r17
	add	r17,r17			; 32 (set per command: sprites use r17/r18)
	movei	#63,r18

col_loop:
	cmpq	#0,r3
	jump	EQ,(r25)		; all columns done
	nop
	load	(r2),r8			; x
	addq	#4,r2
	load	(r2),r9			; src
	addq	#4,r2
	load	(r2),r10		; h
	addq	#4,r2
	subq	#1,r3

	sharq	#3,r10			; ywcount = h >> 3
	move	r10,r11			; yd = ywcount
	move	r11,r0
	subq	#1,r0			; yd <= 0 ?
	jr	PL,yd_ok
	nop
	movei	#100,r11		; yd = 100
yd_ok:
	move	r7,r12
	sub	r10,r12			; yoffs row = viewheight/2 - ywcount
	jr	PL,yoffs_ok
	nop
	moveq	#0,r12			; if (yoffs < 0) yoffs = 0
yoffs_ok:
	move	r7,r13
	add	r10,r13
	subq	#1,r13			; yendoffs row = viewheight/2 + ywcount - 1
	subq	#1,r10			; r10 = ywcount - 1: "ywcount <= 0" is MI
	move	r18,r15			; yw = 63

clip_loop:				; while (yendoffs >= viewheight)
	move	r13,r0
	sub	r6,r0
	jump	MI,(r26)
	nop
	sub	r17,r10			; ywcount -= 32
clip_step:
	jr	PL,clip_next		; while (ywcount <= 0)
	nop
	subq	#1,r15			;     yw--
	add	r11,r10			;     ywcount += yd (sets the flags)
	jr	T,clip_step
	nop
clip_next:
	jump	T,(r22)
	subq	#1,r13			; yendoffs-- (in the delay slot)

clip_done:
	cmpq	#0,r15
	jump	MI,(r24)		; if (yw < 0) next column
	nop
	move	r13,r19
	sub	r12,r19			; rows - 1
	jump	MI,(r24)		; nothing to draw
	nop
	addq	#1,r19			; rows
	move	r9,r0
	add	r15,r0
	loadb	(r0),r16		; col = src[yw]
	move	r13,r1			; p = vbuf + yendoffs * pitch + x
	mult	r5,r1
	add	r8,r1
	add	r4,r1

draw_loop:				; bottom to top, one pixel per pass
	sub	r17,r10			; ywcount -= 32
	jr	MI,draw_step		; ywcount <= 0: next texel
	storeb	r16,(r1)		; *p = col (in the delay slot)
draw_next:
	subq	#1,r19
	jr	NE,draw_loop
	sub	r5,r1			; p -= pitch (in the delay slot)
	jump	T,(r21)			; next column
	nop
draw_step:				; do { ywcount += yd; yw--; } while (ywcount <= 0)
	subq	#1,r15
	add	r11,r10
	jr	MI,draw_step
	nop
	cmpq	#0,r15
	jump	MI,(r21)		; if (yw < 0) break: next column
	nop
	move	r9,r0
	add	r15,r0
	loadb	(r0),r16		; col = src[yw]
	jr	T,draw_next
	nop

draw_done:
next_col:
	jump	T,(r21)
	nop

done:
	moveq	#0,r0
	store	r0,(r14)		; cmd = 0: finished
	jump	T,(r20)
	nop

; ---- one sprite column's posts (used by cmd 4) --------------------------------
; Returns to r27 at the end of the column's post list.
; registers: r4 vbuf, r5 pitch, r6 viewheight,
;  r8 x, r9 shape, r10 post pointer, r11 pixheight, r12 upperedge,
;  r13 endy, r15 newstart, r16 j, r17 ycnt, r18 screndy, r19 scrstarty,
;  r1 vmem, r7 colour, r0 scratch, r31 jump target

spr_post:				; endy = READWORD(line)
	loadb	(r10),r13
	addq	#1,r10
	loadb	(r10),r0
	addq	#1,r10
	shlq	#8,r0
	or	r0,r13
	cmpq	#0,r13
	jump	EQ,(r27)		; end of this column's posts
	nop
	shrq	#1,r13			; endy >>= 1
	loadb	(r10),r15		; newstart = (short) READWORD(line)
	addq	#1,r10
	loadb	(r10),r0
	addq	#1,r10
	shlq	#8,r0
	or	r0,r15
	shlq	#16,r15
	sharq	#16,r15
	loadb	(r10),r16		; j = starty = READWORD(line) >> 1
	addq	#1,r10
	loadb	(r10),r0
	addq	#1,r10
	shlq	#8,r0
	or	r0,r16
	shrq	#1,r16

	move	r11,r0			; ycnt = j * pixheight (32-bit)
	shrq	#16,r0
	move	r16,r17
	mult	r11,r17			; j * (pixheight & $ffff)
	mult	r16,r0			; j * (pixheight >> 16)
	shlq	#16,r0
	add	r0,r17

	move	r17,r18			; screndy = (ycnt >> 6) + upperedge
	shrq	#6,r18
	add	r12,r18

	move	r18,r0			; screndy >= viewheight: nothing of this
	sub	r6,r0			; post can be on screen (rows only grow)
	jump	PL,(r29)
	nop

	move	r4,r1			; vmem = vbuf + lpix (+ screndy * pitch)
	add	r8,r1
	cmpq	#0,r18
	jr	MI,spr_j
	nop
	move	r18,r0
	mult	r5,r0
	add	r0,r1

spr_j:					; for (; j < endy; j++)
	move	r16,r0
	sub	r13,r0
	jump	PL,(r29)
	nop
	move	r18,r19			; scrstarty = screndy
	add	r11,r17			; ycnt += pixheight
	move	r17,r18
	shrq	#6,r18
	add	r12,r18			; screndy = (ycnt >> 6) + upperedge
	cmp	r18,r19			; if (scrstarty != screndy
	jump	EQ,(r30)
	nop
	move	r18,r0			;     && screndy > 0)
	subq	#1,r0
	jump	MI,(r30)
	nop
	move	r9,r0			; col = shape[newstart + j]
	add	r15,r0
	add	r16,r0
	loadb	(r0),r7
	cmpq	#0,r19			; if (scrstarty < 0) scrstarty = 0
	jr	PL,spr_ss_ok
	nop
	moveq	#0,r19
spr_ss_ok:
	move	r6,r0			; if (screndy > viewheight)
	sub	r18,r0
	jr	PL,spr_fill
	nop
	move	r6,r18			;     screndy = viewheight
	move	r13,r16			;     j = endy
spr_fill:				; while (scrstarty < screndy)
	move	r18,r0
	sub	r19,r0			; count = screndy - scrstarty
	jr	MI,spr_jnext
	nop
	jr	EQ,spr_jnext
	nop
spr_fill_loop:
	subq	#1,r0
	storeb	r7,(r1)			;     *vmem = col
	jr	NE,spr_fill_loop
	add	r5,r1			;     vmem += pitch (in the delay slot)
spr_jnext:
	jump	T,(r28)			; -> spr_j
	addq	#1,r16			; j++ (in the delay slot)

; ---- scaled shapes (cmd 4) ---------------------------------------------------
; JRISC version of plat_draw_shapes() in src/host/plat_walls.c: the column
; loop of ScaleShape/SimpleScaleShape, drawing each column with spr_post.
;   arg[0] = plat_shape_t table (actx, shape, pixheight, upperedge, maxwall)
;   arg[1] = count, arg[2..4] = vbuf, pitch, viewheight,
;   arg[5] = wallheight[], result = viewwidth (input!)
; registers (spr_post uses r0, r1, r7, r10, r13, r15-r19, r28-r31):
;  r2 table  r3 wallheight  r8 lpix  r9 shape  r11 pixheight  r12 upperedge
;  r14 viewwidth  r20 i  r21 rightpix  r22 cmdptr  r23 pixcnt  r24 rpix
;  r25 actx  r26 maxwall  r27 return address for spr_post

s4_start:
	movei	#s4_count,r0
	store	r3,(r0)
	load	(r14+6),r3		; wallheight = arg[5] ((r14) is cmd, arg[n] is (r14+n+1))
	load	(r14+7),r14		; viewwidth = result
	movei	#spr_j,r28
	movei	#spr_post,r29
	movei	#spr_jnext,r30
	movei	#s4_colnext,r27
s4_obj:
	movei	#s4_count,r0
	load	(r0),r1
	cmpq	#0,r1
	movei	#s4_done,r31
	jump	EQ,(r31)
	nop
	subq	#1,r1
	store	r1,(r0)
	load	(r2),r25		; actx
	addq	#4,r2
	load	(r2),r9			; shape
	addq	#4,r2
	load	(r2),r11		; pixheight
	addq	#4,r2
	load	(r2),r12		; upperedge
	addq	#4,r2
	load	(r2),r26		; maxwall
	addq	#4,r2
	loadw	(r9),r20		; i = leftpix
	move	r9,r0
	addq	#2,r0
	loadw	(r0),r21		; rightpix
	addq	#2,r0
	move	r0,r22			; cmdptr = dataofs
	move	r20,r23
	mult	r11,r23			; pixcnt = i * pixheight
	move	r23,r24
	sharq	#6,r24
	add	r25,r24			; rpix = (pixcnt >> 6) + actx
s4_texel:				; for (; i <= rightpix; i++, cmdptr++)
	movei	#s4_obj,r31
	move	r21,r0
	sub	r20,r0
	jump	MI,(r31)
	nop
	move	r24,r8			; lpix = rpix
	move	r8,r0
	sub	r14,r0
	jump	PL,(r31)		; if (lpix >= viewwidth) break
	nop
	add	r11,r23			; pixcnt += pixheight
	move	r23,r24
	sharq	#6,r24
	add	r25,r24			; rpix = (pixcnt >> 6) + actx
	movei	#s4_tnext,r31
	cmp	r8,r24
	jump	EQ,(r31)		; lpix == rpix
	nop
	move	r24,r0
	subq	#1,r0
	jump	MI,(r31)		; rpix <= 0
	nop
	cmpq	#0,r8
	jr	PL,s4_l_ok
	nop
	moveq	#0,r8			; if (lpix < 0) lpix = 0
s4_l_ok:
	move	r14,r0
	sub	r24,r0
	jr	PL,s4_r_ok
	nop
	move	r14,r24			; if (rpix > viewwidth) rpix = viewwidth,
	move	r21,r20			;     i = rightpix (+1 below)
s4_r_ok:
	loadw	(r22),r0
	add	r9,r0
	movei	#s4_cline,r1
	store	r0,(r1)			; cline = shape + *cmdptr
s4_col:					; while (lpix < rpix)
	movei	#s4_tnext,r31
	move	r8,r0
	sub	r24,r0
	jump	PL,(r31)
	nop
	move	r8,r0			; if (wallheight[lpix] <= maxwall)
	shlq	#2,r0
	add	r3,r0
	load	(r0),r0
	move	r26,r1
	sub	r0,r1
	jump	MI,(r27)		; -> s4_colnext
	nop
	movei	#s4_cline,r0
	load	(r0),r10
	jump	T,(r29)			; draw the column (spr_post), back to r27
	nop
s4_colnext:
	movei	#s4_col,r31
	jump	T,(r31)
	addq	#1,r8			; lpix++ (in the delay slot)
s4_tnext:
	addq	#1,r20
	movei	#s4_texel,r31
	jump	T,(r31)
	addq	#2,r22			; cmdptr++ (in the delay slot)
s4_done:
	movei	#$F03FFC,r0
	load	(r0),r14
	moveq	#0,r0
	store	r0,(r14)		; cmd = 0: finished
	movei	#gpu_start,r0		; reload the wall drawer's registers
	jump	T,(r0)
	nop

	.long
s4_count:
	dc.l	0
s4_cline:
	dc.l	0

; ---- raycast (cmd 3) --------------------------------------------------------
; JRISC version of plat_raycast_c() in src/host/plat_raycast.c (Wolf4SDL's
; AsmRefresh without the pushwall cases): fills the wall column table,
; wallheight[] and spotvis, and min_wallheight/ncols in the plat_raycast_t.
;
; registers
;  r1  pixx        r2  xtile       r3  ytile       r4  xtilestep
;  r5  ytilestep   r6  xintercept  r7  yintercept  r8  xstep / side
;  r9  ystep / texture             r10 xspot       r11 yspot / return
;  r12 tilehit     r13 tilemap     r14 variables   r15 column table pointer
;  r16 spotvis     r18 vborder / FMUL a           r19 hborder / FMUL b
;  r20 ytilestep sign mask      r21 xtilestep sign mask (in the loops)
;  r23 calc_height return          r24 vert_check  r25 horiz_check
;  r26 vertentry   r27 horizentry  r28 1           r29 passvert
;  r30 passhoriz   r0, r17, r20, r21, r31 scratch

; variables: load/store (r14+n)
V_LASTSIDE	equ	1
V_LASTINT	equ	2
V_LASTTILE	equ	3
V_LASTTEX	equ	4
V_POSTSRC	equ	5
V_POSTX		equ	6
V_RC		equ	7
V_WALLH		equ	8
V_MINWH		equ	9
V_VIEWX		equ	10
V_VIEWY		equ	11
V_VIEWSIN	equ	12
V_VIEWCOS	equ	13
V_HEIGHTNUM	equ	14
V_XPU		equ	15
V_XPD		equ	16
V_YPU		equ	17
V_YPD		equ	18
V_FINETAN	equ	19
V_PIXANGLE	equ	20
V_DOORPOS	equ	21
V_HWALL		equ	22
V_VWALL		equ	23
V_HDOOR		equ	24
V_VDOOR		equ	25
V_HDOORSIDE	equ	26
V_VDOORSIDE	equ	27
V_VIEWWIDTH	equ	28
V_MIDANGLE	equ	29
V_FOCALTX	equ	30
V_FOCALTY	equ	31
V_COLS		equ	32

; pushwall parameters: load/store (r14+n) with r14 = pw_block-4
PW_X		equ	1
PW_Y		equ	2
PW_DIR		equ	3			; 0 north, 1 east, 2 south, 3 west
PW_POS		equ	4
PW_TILE		equ	5
PW_BACK		equ	6
PW_TEXDELTA	equ	7
PW_FTX		equ	8
PW_FTY		equ	9

; r18 = FixedMul(r18, r19), exactly as in wl_def.h; uses r0, r17, r20, r21
.macro FMUL
	move	r18,r20
	shrq	#16,r20			; ah
	move	r19,r21
	shrq	#16,r21			; bh
	move	r18,r0
	mult	r19,r0			; lo = al * bl
	moveq	#1,r17
	shlq	#15,r17
	add	r0,r17			; t = lo + $8000, C = carry
	moveq	#0,r0
	addc	r0,r0
	shlq	#16,r0
	shrq	#16,r17
	add	r0,r17			; (t >> 16) + (carry << 16)
	move	r20,r0
	mult	r19,r0			; + ah * bl
	add	r0,r17
	move	r21,r0
	mult	r18,r0			; + al * bh
	add	r0,r17
	move	r20,r0
	mult	r21,r0			; + (ah * bh) << 16
	shlq	#16,r0
	add	r0,r17
	move	r18,r0			; if (a < 0) -= b << 16
	sharq	#31,r0
	move	r19,r20
	shlq	#16,r20
	and	r20,r0
	sub	r0,r17
	move	r19,r0			; if (b < 0) -= a << 16
	sharq	#31,r0
	move	r18,r20
	shlq	#16,r20
	and	r20,r0
	sub	r0,r17
	move	r17,r18
.endm

; record the current post: cols[n++] = { postx, postsource, wallheight[postx] }
.macro SCALE_POST
	load	(r14+V_POSTX),r0
	store	r0,(r15)
	load	(r14+V_POSTSRC),r17
	store	r17,(r15+1)
	load	(r14+V_WALLH),r17
	shlq	#2,r0
	add	r0,r17
	load	(r17),r17
	store	r17,(r15+2)
	addq	#12,r15
.endm

ray_start:
	move	r2,r15			; r15 = plat_raycast_t (for now)
	movei	#pw_block-4,r14		; pushwall parameters (rc fields 24-29)
	load	(r15+25),r0
	store	r0,(r14+PW_X)
	load	(r15+26),r0
	store	r0,(r14+PW_Y)
	load	(r15+27),r0
	store	r0,(r14+PW_DIR)
	load	(r15+28),r0
	store	r0,(r14+PW_POS)
	load	(r15+29),r0
	store	r0,(r14+PW_TILE)
	movei	#pw_hblock-4,r14	; the same, x and y swapped
	store	r0,(r14+PW_TILE)
	load	(r15+28),r0
	store	r0,(r14+PW_POS)
	load	(r15+26),r0
	store	r0,(r14+PW_X)
	load	(r15+25),r0
	store	r0,(r14+PW_Y)
	load	(r15+27),r0
	moveq	#3,r1
	sub	r0,r1
	store	r1,(r14+PW_DIR)
	movei	#pw_block-4,r14
	load	(r15+5),r0
	store	r0,(r14+PW_FTX)
	load	(r15+6),r17
	store	r17,(r14+PW_FTY)
	moveq	#0,r1
	store	r1,(r14+PW_BACK)
	load	(r15+24),r1		; pwall
	movei	#pw_none,r31
	cmpq	#0,r1
	jump	EQ,(r31)
	nop
	shlq	#6,r0			; player in the pushwall's back tile:
	add	r17,r0			; tilemap[focaltx][focalty] == 64
	load	(r15+9),r17
	add	r17,r0
	loadb	(r0),r0
	movei	#64,r17
	cmp	r17,r0
	jump	NE,(r31)
	nop
	moveq	#1,r0
	store	r0,(r14+PW_BACK)
pw_none:
	movei	#ray_vars-4,r14
	store	r2,(r14+V_RC)
	load	(r15),r0
	store	r0,(r14+V_VIEWX)
	moveq	#0,r1
	subq	#1,r1
	shrq	#16,r1			; $ffff
	move	r0,r17
	and	r1,r17
	store	r17,(r14+V_XPD)		; xpartialdown = viewx & $ffff
	addq	#1,r1			; $10000
	move	r1,r20
	sub	r17,r20
	store	r20,(r14+V_XPU)		; xpartialup = $10000 - xpartialdown
	load	(r15+1),r0
	store	r0,(r14+V_VIEWY)
	subq	#1,r1
	move	r0,r17
	and	r1,r17
	store	r17,(r14+V_YPD)
	addq	#1,r1
	sub	r17,r1
	store	r1,(r14+V_YPU)
	load	(r15+2),r0
	store	r0,(r14+V_VIEWSIN)
	load	(r15+3),r0
	store	r0,(r14+V_VIEWCOS)
	load	(r15+4),r0
	store	r0,(r14+V_MIDANGLE)
	load	(r15+5),r0
	store	r0,(r14+V_FOCALTX)
	load	(r15+6),r0
	store	r0,(r14+V_FOCALTY)
	load	(r15+7),r0
	store	r0,(r14+V_VIEWWIDTH)
	load	(r15+8),r0
	store	r0,(r14+V_HEIGHTNUM)
	load	(r15+9),r13		; tilemap
	load	(r15+10),r16		; spotvis
	load	(r15+11),r0
	store	r0,(r14+V_FINETAN)
	load	(r15+12),r0
	store	r0,(r14+V_PIXANGLE)
	load	(r15+13),r0
	store	r0,(r14+V_DOORPOS)
	load	(r15+14),r0
	store	r0,(r14+V_HWALL)
	load	(r15+15),r0
	store	r0,(r14+V_VWALL)
	load	(r15+16),r0
	store	r0,(r14+V_HDOOR)
	load	(r15+17),r0
	store	r0,(r14+V_VDOOR)
	load	(r15+18),r0
	store	r0,(r14+V_HDOORSIDE)
	load	(r15+19),r0
	store	r0,(r14+V_VDOORSIDE)
	load	(r15+21),r0
	store	r0,(r14+V_WALLH)
	load	(r15+20),r0
	store	r0,(r14+V_COLS)
	move	r15,r17
	move	r0,r15			; r15 = column table
	movei	#92,r0
	add	r0,r17
	load	(r17),r0
	store	r0,(r14+V_MINWH)	; min_wallheight (offset 92)

	moveq	#0,r0
	subq	#1,r0
	store	r0,(r14+V_LASTSIDE)	; lastside = -1
	moveq	#0,r0
	store	r0,(r14+V_LASTINT)
	store	r0,(r14+V_LASTTILE)
	store	r0,(r14+V_LASTTEX)
	store	r0,(r14+V_POSTSRC)
	store	r0,(r14+V_POSTX)

	moveq	#1,r28
	movei	#vert_check,r24
	movei	#horiz_check,r25
	movei	#vertentry,r26
	movei	#horizentry,r27
	movei	#passvert,r29
	movei	#passhoriz,r30
	moveq	#0,r1			; pixx = 0
	load	(r14+V_VIEWWIDTH),r0
	cmpq	#0,r0
	movei	#ray_end,r0
	jump	EQ,(r0)
	nop

col_start:
	movei	#pw_texdelta,r0		; texdelta = 0
	moveq	#0,r17
	store	r17,(r0)
	load	(r14+V_PIXANGLE),r0	; angl = midangle + pixelangle[pixx]
	move	r1,r17
	add	r17,r17
	add	r17,r0
	loadw	(r0),r17
	shlq	#16,r17
	sharq	#16,r17
	load	(r14+V_MIDANGLE),r0
	add	r0,r17
	jr	PL,ca1
	nop
	movei	#3600,r0		; if (angl < 0) angl += 3600
	add	r0,r17
ca1:
	movei	#3600,r0		; if (angl >= 3600) angl -= 3600
	move	r17,r18
	sub	r0,r18
	jr	MI,ca2
	nop
	move	r18,r17
ca2:
	load	(r14+V_FINETAN),r18
	movei	#900,r0
	move	r17,r19
	sub	r0,r19			; r19 = angl - 900
	movei	#q1,r0
	jump	PL,(r0)
	nop
					; angl < 900
	moveq	#1,r4
	moveq	#0,r5
	subq	#1,r5
	movei	#899,r0			; xstep = finetangent[900-1-angl]
	sub	r17,r0
	shlq	#2,r0
	add	r18,r0
	load	(r0),r8
	move	r17,r0			; ystep = -finetangent[angl]
	shlq	#2,r0
	add	r18,r0
	load	(r0),r9
	neg	r9
	load	(r14+V_XPU),r10
	load	(r14+V_YPD),r11
	movei	#cset,r0
	jump	T,(r0)
	nop
q1:
	movei	#900,r0
	move	r19,r20
	sub	r0,r20			; r20 = angl - 1800
	movei	#q2,r0
	jump	PL,(r0)
	nop
					; angl < 1800
	moveq	#0,r4
	subq	#1,r4
	move	r4,r5
	move	r19,r0			; xstep = -finetangent[angl-900]
	shlq	#2,r0
	add	r18,r0
	load	(r0),r8
	neg	r8
	movei	#899,r0			; ystep = -finetangent[1800-1-angl]
	sub	r19,r0
	shlq	#2,r0
	add	r18,r0
	load	(r0),r9
	neg	r9
	load	(r14+V_XPD),r10
	load	(r14+V_YPD),r11
	movei	#cset,r0
	jump	T,(r0)
	nop
q2:
	movei	#900,r0
	move	r20,r21
	sub	r0,r21			; r21 = angl - 2700
	movei	#q3,r0
	jump	PL,(r0)
	nop
					; angl < 2700
	moveq	#0,r4
	subq	#1,r4
	moveq	#1,r5
	movei	#899,r0			; xstep = -finetangent[2700-1-angl]
	sub	r20,r0
	shlq	#2,r0
	add	r18,r0
	load	(r0),r8
	neg	r8
	move	r20,r0			; ystep = finetangent[angl-1800]
	shlq	#2,r0
	add	r18,r0
	load	(r0),r9
	load	(r14+V_XPD),r10
	load	(r14+V_YPU),r11
	movei	#cset,r0
	jump	T,(r0)
	nop
q3:					; angl < 3600
	moveq	#1,r4
	moveq	#1,r5
	move	r21,r0			; xstep = finetangent[angl-2700]
	shlq	#2,r0
	add	r18,r0
	load	(r0),r8
	movei	#899,r0			; ystep = finetangent[3600-1-angl]
	sub	r21,r0
	shlq	#2,r0
	add	r18,r0
	load	(r0),r9
	load	(r14+V_XPU),r10
	load	(r14+V_YPU),r11
cset:
	move	r9,r18			; yintercept = FixedMul(ystep, xpartial) + viewy
	move	r10,r19
	FMUL
	load	(r14+V_VIEWY),r0
	add	r0,r18
	move	r18,r7
	load	(r14+V_FOCALTX),r2	; xtile = focaltx + xtilestep
	add	r4,r2
	move	r2,r10			; xspot = (xtile << 6) + (yintercept >> 16)
	shlq	#6,r10
	move	r7,r0
	shrq	#16,r0
	add	r0,r10
	move	r8,r18			; xintercept = FixedMul(xstep, ypartial) + viewx
	move	r11,r19
	FMUL
	load	(r14+V_VIEWX),r0
	add	r0,r18
	move	r18,r6
	load	(r14+V_FOCALTY),r3	; ytile = focalty + ytilestep
	add	r5,r3
	move	r6,r11			; yspot = ((xintercept >> 16) << 6) + ytile
	shrq	#16,r11
	shlq	#6,r11
	add	r3,r11
	movei	#vborder,r18
	movei	#hborder,r19
	move	r5,r20
	sharq	#1,r20			; ytilestep < 0 ? -1 : 0
	move	r4,r21
	sharq	#1,r21			; xtilestep < 0 ? -1 : 0
	movei	#pw_back,r0
	load	(r0),r0
	cmpq	#0,r0
	movei	#pw_backtile,r0
	jump	NE,(r0)			; player in the pushwall's back tile
	nop
	jump	T,(r24)
	nop

; -- the two stepping loops ---------------------------------------------------

vert_check:				; ((yintercept >> 16) - ytile) * ytilestep >= 0
	move	r7,r0
	sharq	#16,r0
	sub	r3,r0
	xor	r20,r0
	sub	r20,r0			; negate if ytilestep < 0
	jump	PL,(r27)		; -> horizentry
	nop
vertentry:
	move	r7,r0			; yintercept outside 0..64<<16-1
	shrq	#22,r0
	move	r2,r17			; or xtile outside 0..63
	shrq	#6,r17
	or	r17,r0
	jump	NE,(r18)		; -> vborder
	nop
	move	r13,r0
	add	r10,r0
	loadb	(r0),r12		; tilehit = tilemap[xspot]
	cmpq	#0,r12
	jump	EQ,(r29)		; -> passvert
	nop
	movei	#vert_hit,r0
	jump	T,(r0)
	nop
passvert:
	move	r16,r0
	add	r10,r0
	storeb	r28,(r0)		; spotvis[xspot] = 1
	add	r4,r2			; xtile += xtilestep
	add	r9,r7			; yintercept += ystep
	move	r2,r10
	shlq	#6,r10
	move	r7,r0
	shrq	#16,r0
	jump	T,(r24)
	add	r0,r10			; xspot (in the delay slot)

horiz_check:				; ((xintercept >> 16) - xtile) * xtilestep >= 0
	move	r6,r0
	sharq	#16,r0
	sub	r2,r0
	xor	r21,r0
	sub	r21,r0			; negate if xtilestep < 0
	jump	PL,(r26)		; -> vertentry
	nop
horizentry:
	move	r6,r0
	shrq	#22,r0
	move	r3,r17
	shrq	#6,r17
	or	r17,r0
	jump	NE,(r19)		; -> hborder
	nop
	move	r13,r0
	add	r11,r0
	loadb	(r0),r12		; tilehit = tilemap[yspot]
	cmpq	#0,r12
	jump	EQ,(r30)		; -> passhoriz
	nop
	movei	#horiz_hit,r0
	jump	T,(r0)
	nop
passhoriz:
	move	r16,r0
	add	r11,r0
	storeb	r28,(r0)		; spotvis[yspot] = 1
	add	r5,r3			; ytile += ytilestep
	add	r8,r6			; xintercept += xstep
	move	r6,r11
	shrq	#16,r11
	shlq	#6,r11
	jump	T,(r25)
	add	r3,r11			; yspot (in the delay slot)

; -- leaving the map ------------------------------------------------------------

vborder:
	cmpq	#0,r2
	jr	PL,vb1
	nop
	moveq	#0,r6
	jr	T,vb3
	moveq	#0,r2
vb1:
	move	r2,r0
	shrq	#6,r0
	jr	EQ,vb2
	nop
	moveq	#1,r6
	shlq	#22,r6
	moveq	#31,r2
	jr	T,vb3
	addq	#32,r2
vb2:
	move	r6,r2
	sharq	#16,r2
vb3:
	cmpq	#0,r7
	jr	PL,vb4
	nop
	moveq	#0,r7
	jr	T,vb6
	moveq	#0,r3
vb4:
	move	r7,r0
	shrq	#22,r0
	jr	EQ,vb6
	nop
	moveq	#1,r7
	shlq	#22,r7
	moveq	#31,r3
	addq	#32,r3
vb6:
	moveq	#0,r12
	movei	#hit_horiz_wall,r0
	jump	T,(r0)
	nop

hborder:
	cmpq	#0,r3
	jr	PL,hb1
	nop
	moveq	#0,r7
	jr	T,hb3
	moveq	#0,r3
hb1:
	move	r3,r0
	shrq	#6,r0
	jr	EQ,hb2
	nop
	moveq	#1,r7
	shlq	#22,r7
	moveq	#31,r3
	jr	T,hb3
	addq	#32,r3
hb2:
	move	r7,r3
	sharq	#16,r3
hb3:
	cmpq	#0,r6
	jr	PL,hb4
	nop
	moveq	#0,r6
	jr	T,hb6
	moveq	#0,r2
hb4:
	move	r6,r0
	shrq	#22,r0
	jr	EQ,hb6
	nop
	moveq	#1,r6
	shlq	#22,r6
	moveq	#31,r2
	addq	#32,r2
hb6:
	moveq	#0,r12
	movei	#hit_vert_wall,r0
	jump	T,(r0)
	nop

; -- hits from the vertical loop -------------------------------------------------

vert_hit:
	btst	#7,r12
	movei	#vv_wall,r0
	jump	EQ,(r0)
	nop
	move	r9,r17			; door: yintbuf = yintercept + (ystep >> 1)
	sharq	#1,r17
	add	r7,r17
	move	r17,r0
	sharq	#16,r0
	move	r7,r31
	sharq	#16,r31
	cmp	r0,r31
	jump	NE,(r29)		; other tile -> passvert
	nop
	move	r12,r0
	shlq	#25,r0
	shrq	#24,r0			; (tilehit & $7f) * 2
	load	(r14+V_DOORPOS),r31
	add	r0,r31
	loadw	(r31),r31		; doorposition
	move	r17,r0
	shlq	#16,r0
	shrq	#16,r0
	sub	r31,r0
	jump	MI,(r29)		; (word)yintbuf < doorposition -> passvert
	nop
	move	r17,r7			; yintercept = yintbuf
	move	r2,r6
	shlq	#16,r6
	movei	#$8000,r0
	or	r0,r6			; xintercept = (xtile << 16) | $8000
	move	r7,r3
	sharq	#16,r3			; ytile
	move	r7,r9			; texture = ((yintercept - doorpos) >> 4) & 4032
	sub	r31,r9
	sharq	#4,r9
	movei	#4032,r0
	and	r0,r9
	load	(r14+V_VDOOR),r31
	movei	#door_common,r0
	jump	T,(r0)
	nop
vv_wall:
	movei	#64,r0
	cmp	r0,r12
	movei	#pw_vert,r0
	jump	EQ,(r0)			; the moving pushwall
	nop
	move	r2,r6
	shlq	#16,r6			; xintercept = xtile << 16
	move	r7,r3
	sharq	#16,r3			; ytile = yintercept >> 16
hit_vert_wall:
	movei	#pw_texdelta,r0		; texture = ((yintercept + texdelta) >> 4) & 4032
	load	(r0),r9
	add	r7,r9
	sharq	#4,r9
	movei	#4032,r0
	and	r0,r9
	cmpq	#1,r4
	jr	EQ,hv_chk
	nop
	sub	r9,r0			; xtilestep == -1: texture = 4032 - texture
	move	r0,r9
	moveq	#1,r0
	shlq	#16,r0
	add	r0,r6			; xintercept += TILEGLOBAL
hv_chk:
	movei	#hv_new,r17
	load	(r14+V_LASTSIDE),r0
	cmpq	#1,r0
	jump	NE,(r17)
	nop
	load	(r14+V_LASTINT),r0
	cmp	r2,r0
	jump	NE,(r17)
	nop
	load	(r14+V_LASTTILE),r0
	cmp	r12,r0
	jump	NE,(r17)
	nop
	btst	#6,r0
	jump	NE,(r17)
	nop
	movei	#ray_next,r11
	movei	#continue_post,r0
	jump	T,(r0)
	nop
hv_new:
	moveq	#1,r8
	movei	#hv_new2,r11
	movei	#new_post,r0
	jump	T,(r0)
	nop
hv_new2:
	store	r2,(r14+V_LASTINT)	; lastintercept = xtile
	btst	#6,r12
	movei	#hv_plain,r31
	jump	EQ,(r31)
	nop
	move	r7,r3
	sharq	#16,r3			; ytile = yintercept >> 16
	move	r2,r0
	sub	r4,r0
	shlq	#6,r0
	add	r3,r0
	add	r13,r0
	loadb	(r0),r0			; tilemap[xtile - xtilestep][ytile]
	btst	#7,r0
	jump	EQ,(r31)
	nop
	load	(r14+V_VDOORSIDE),r0
	jr	T,hv_set
	nop
hv_plain:
	move	r12,r0
	shlq	#26,r0
	shrq	#24,r0			; (tilehit & 63) * 4
	load	(r14+V_VWALL),r17
	add	r17,r0
	load	(r0),r0
hv_set:
	add	r9,r0
	store	r0,(r14+V_POSTSRC)	; postsource = page + texture
	movei	#ray_next,r0
	jump	T,(r0)
	nop

; -- hits from the horizontal loop -----------------------------------------------

horiz_hit:
	btst	#7,r12
	movei	#hh_wall,r0
	jump	EQ,(r0)
	nop
	move	r8,r17			; door: xintbuf = xintercept + (xstep >> 1)
	sharq	#1,r17
	add	r6,r17
	move	r17,r0
	sharq	#16,r0
	move	r6,r31
	sharq	#16,r31
	cmp	r0,r31
	jump	NE,(r30)		; other tile -> passhoriz
	nop
	move	r12,r0
	shlq	#25,r0
	shrq	#24,r0
	load	(r14+V_DOORPOS),r31
	add	r0,r31
	loadw	(r31),r31
	move	r17,r0
	shlq	#16,r0
	shrq	#16,r0
	sub	r31,r0
	jump	MI,(r30)
	nop
	move	r17,r6			; xintercept = xintbuf
	move	r3,r7
	shlq	#16,r7
	movei	#$8000,r0
	add	r0,r7			; yintercept = (ytile << 16) + $8000
	move	r6,r2
	sharq	#16,r2			; xtile
	move	r6,r9
	sub	r31,r9
	sharq	#4,r9
	movei	#4032,r0
	and	r0,r9
	load	(r14+V_HDOOR),r31
	movei	#door_common,r0
	jump	T,(r0)
	nop
hh_wall:
	movei	#64,r0
	cmp	r0,r12
	movei	#pw_horiz,r0
	jump	EQ,(r0)			; the moving pushwall
	nop
	move	r3,r7
	shlq	#16,r7			; yintercept = ytile << 16
	move	r6,r2
	sharq	#16,r2			; xtile = xintercept >> 16
hit_horiz_wall:
	movei	#pw_texdelta,r0		; texture = ((xintercept + texdelta) >> 4) & 4032
	load	(r0),r9
	add	r6,r9
	sharq	#4,r9
	movei	#4032,r0
	and	r0,r9
	cmpq	#1,r5
	jr	EQ,hh_pos
	nop
	moveq	#1,r17			; ytilestep == -1: yintercept += TILEGLOBAL
	shlq	#16,r17
	jr	T,hh_chk
	add	r17,r7
hh_pos:
	sub	r9,r0			; texture = 4032 - texture
	move	r0,r9
hh_chk:
	movei	#hh_new,r17
	load	(r14+V_LASTSIDE),r0
	cmpq	#0,r0
	jump	NE,(r17)
	nop
	load	(r14+V_LASTINT),r0
	cmp	r3,r0
	jump	NE,(r17)
	nop
	load	(r14+V_LASTTILE),r0
	cmp	r12,r0
	jump	NE,(r17)
	nop
	btst	#6,r0
	jump	NE,(r17)
	nop
	movei	#ray_next,r11
	movei	#continue_post,r0
	jump	T,(r0)
	nop
hh_new:
	moveq	#0,r8
	movei	#hh_new2,r11
	movei	#new_post,r0
	jump	T,(r0)
	nop
hh_new2:
	store	r3,(r14+V_LASTINT)	; lastintercept = ytile
	btst	#6,r12
	movei	#hh_plain,r31
	jump	EQ,(r31)
	nop
	move	r6,r2
	sharq	#16,r2			; xtile = xintercept >> 16
	move	r2,r0
	shlq	#6,r0
	add	r3,r0
	sub	r5,r0
	add	r13,r0
	loadb	(r0),r0			; tilemap[xtile][ytile - ytilestep]
	btst	#7,r0
	jump	EQ,(r31)
	nop
	load	(r14+V_HDOORSIDE),r0
	jr	T,hh_set
	nop
hh_plain:
	move	r12,r0
	shlq	#26,r0
	shrq	#24,r0
	load	(r14+V_HWALL),r17
	add	r17,r0
	load	(r0),r0
hh_set:
	add	r9,r0
	store	r0,(r14+V_POSTSRC)
	movei	#ray_next,r0
	jump	T,(r0)
	nop

; -- doors (r9 texture, r31 door page table) -------------------------------------

door_common:
	load	(r14+V_LASTTILE),r0
	cmp	r12,r0
	jr	NE,dc_new
	nop
	movei	#ray_next,r11
	movei	#continue_post,r0
	jump	T,(r0)
	nop
dc_new:
	moveq	#2,r8
	movei	#dc_new2,r11
	movei	#new_post,r0
	jump	T,(r0)
	nop
dc_new2:
	move	r12,r0
	shlq	#25,r0
	shrq	#23,r0			; (tilehit & $7f) * 4
	add	r31,r0
	load	(r0),r0
	add	r9,r0
	store	r0,(r14+V_POSTSRC)
	movei	#ray_next,r0
	jump	T,(r0)
	nop

; -- posts (r9 texture, r8 side, r12 tilehit; return to r11) ---------------------
; use only r0, r10, r17-r21, r23 (and r15): r31 must survive

continue_post:
	move	r1,r0
	shlq	#30,r0			; pixx & 3
	movei	#cp_new,r17
	jump	EQ,(r17)
	nop
	load	(r14+V_LASTTEX),r0
	cmp	r9,r0
	jump	NE,(r17)
	nop
	SCALE_POST
	store	r1,(r14+V_POSTX)	; postx = pixx
	load	(r14+V_WALLH),r0	; wallheight[pixx] = wallheight[pixx-1]
	move	r1,r17
	shlq	#2,r17
	add	r17,r0
	subq	#4,r0
	load	(r0),r17
	addq	#4,r0
	store	r17,(r0)
	jump	T,(r11)
	nop
cp_new:
	SCALE_POST
	movei	#cp_h,r23
	movei	#calc_height,r0
	jump	T,(r0)
	nop
cp_h:
	load	(r14+V_WALLH),r0	; wallheight[pixx] = CalcHeight()
	move	r1,r18
	shlq	#2,r18
	add	r18,r0
	store	r17,(r0)
	load	(r14+V_POSTSRC),r0	; postsource += texture - lasttexture
	add	r9,r0
	load	(r14+V_LASTTEX),r17
	sub	r17,r0
	store	r0,(r14+V_POSTSRC)
	store	r1,(r14+V_POSTX)
	store	r9,(r14+V_LASTTEX)
	jump	T,(r11)
	nop

new_post:
	load	(r14+V_LASTSIDE),r0
	cmpq	#-1,r0
	movei	#np_skip,r17
	jump	EQ,(r17)
	nop
	SCALE_POST
np_skip:
	store	r8,(r14+V_LASTSIDE)
	store	r12,(r14+V_LASTTILE)
	store	r9,(r14+V_LASTTEX)
	movei	#np_h,r23
	movei	#calc_height,r0
	jump	T,(r0)
	nop
np_h:
	load	(r14+V_WALLH),r0
	move	r1,r18
	shlq	#2,r18
	add	r18,r0
	store	r17,(r0)
	store	r1,(r14+V_POSTX)
	jump	T,(r11)
	nop

; r17 = CalcHeight() (min_wallheight updated); uses r0, r10, r17-r21
calc_height:
	load	(r14+V_VIEWX),r0
	move	r6,r18
	sub	r0,r18
	load	(r14+V_VIEWCOS),r19
	FMUL
	move	r18,r10
	load	(r14+V_VIEWY),r0
	move	r7,r18
	sub	r0,r18
	load	(r14+V_VIEWSIN),r19
	FMUL
	sub	r18,r10			; z
	movei	#$5800,r0		; if (z < MINDIST) z = MINDIST
	move	r10,r17
	sub	r0,r17
	jr	PL,ch_ok
	nop
	move	r0,r10
ch_ok:
	sharq	#8,r10
	load	(r14+V_HEIGHTNUM),r17
	div	r10,r17			; height = heightnumerator / (z >> 8)
	load	(r14+V_MINWH),r0
	move	r17,r19
	sub	r0,r19
	jr	PL,ch_ret
	nop
	store	r17,(r14+V_MINWH)
ch_ret:
	jump	T,(r23)
	nop

; -- next column / end -----------------------------------------------------------

ray_next:
	addq	#1,r1
	load	(r14+V_VIEWWIDTH),r0
	cmp	r0,r1
	movei	#col_start,r0
	jump	MI,(r0)
	nop
	SCALE_POST			; the last post
ray_end:
	load	(r14+V_COLS),r17	; ncols = (r15 - cols) / 12
	move	r15,r0
	sub	r17,r0
	moveq	#12,r17
	div	r17,r0
	load	(r14+V_RC),r17
	movei	#88,r18
	add	r18,r17
	store	r0,(r17)		; rc->ncols
	load	(r14+V_MINWH),r0
	addq	#4,r17
	store	r0,(r17)		; rc->min_wallheight
	movei	#$F03FFC,r0
	load	(r0),r14
	moveq	#0,r0
	store	r0,(r14)		; cmd = 0: finished
	movei	#gpu_start,r0		; reload the drawers' registers
	jump	T,(r0)
	nop

; ---- moving pushwall (the tilehit == 64 cases of AsmRefresh) ----------------
; While this code runs r14 points to pw_block; it is set back to ray_vars
; before jumping to a hit or back into a loop. Scratch: r0, r12, r17, r22,
; r23, r31 (the loops' registers stay intact for passvert/passhoriz).


; r23 = (r17 * r22) >> 6, the 32-bit product wrapping as in C (r22 <= 64);
; uses r31
.macro MULN
	move	r17,r23
	mult	r22,r23			; low half (unsigned) * n
	move	r17,r31
	sharq	#16,r31
	imult	r22,r31			; high half (signed) * n
	shlq	#16,r31
	add	r31,r23
	sharq	#6,r23
.endm

; The horizontal loop's case is the vertical one with x and y exchanged:
; pw_horiz swaps the register pairs and uses pw_hblock (pwallx/pwally
; swapped, direction 3-dir: north<->west, east<->south); the exits below
; swap back and continue in the other loop / with the other hit function.
.macro PWSWAP
	move	r2,r0
	move	r3,r2
	move	r0,r3			; xtile <-> ytile
	move	r6,r0
	move	r7,r6
	move	r0,r7			; xintercept <-> yintercept
	move	r8,r0
	move	r9,r8
	move	r0,r9			; xstep <-> ystep
.endm

pw_passvert:				; pass the tile (in the loop we came from)
	movei	#pw_block-4,r0
	cmp	r0,r14
	movei	#ray_vars-4,r14
	jump	EQ,(r29)
	nop
	PWSWAP
	jump	T,(r30)
	nop
pw_vhit:				; tilehit = pwalltile; HitVertWall (swapped:
	load	(r14+PW_TILE),r12	; HitHorizWall)
	movei	#pw_block-4,r0
	cmp	r0,r14
	movei	#ray_vars-4,r14
	movei	#hit_vert_wall,r0
	jump	EQ,(r0)
	nop
	PWSWAP
	movei	#hit_horiz_wall,r0
	jump	T,(r0)
	nop
pw_hhit:				; tilehit = pwalltile; HitHorizWall (swapped:
	load	(r14+PW_TILE),r12	; HitVertWall)
	movei	#pw_block-4,r0
	cmp	r0,r14
	movei	#ray_vars-4,r14
	movei	#hit_horiz_wall,r0
	jump	EQ,(r0)
	nop
	PWSWAP
	movei	#hit_vert_wall,r0
	jump	T,(r0)
	nop
pw_tex:					; texdelta = -P (r22)
	movei	#pw_texdelta,r23
	neg	r22
	store	r22,(r23)
	jump	T,(r0)			; r0: where to go on
	nop

; -- player in the back tile (start of a column) ----------------------------------
pw_backtile:
	movei	#pw_block-4,r14
	load	(r14+PW_DIR),r0
	load	(r14+PW_POS),r12
	movei	#64,r22
	sub	r12,r22			; n = 64 - pwallpos
	movei	#bt_ns,r31
	cmpq	#1,r0			; east && xtilestep == 1
	jr	NE,bt_w
	nop
	cmpq	#1,r4
	jump	NE,(r31)
	nop
	jr	T,bt_ew
	nop
bt_w:
	cmpq	#3,r0			; west && xtilestep == -1
	jump	NE,(r31)
	nop
	cmpq	#1,r4
	jump	EQ,(r31)
	nop
bt_ew:					; yintbuf = yint - ((ystep*(64-pos))>>6)
	move	r9,r17
	MULN
	move	r7,r17
	sub	r23,r17
	move	r17,r31
	sharq	#16,r31
	load	(r14+PW_FTY),r23
	movei	#bt_done,r0
	cmp	r23,r31
	jump	NE,(r0)			; not the pushwall's back
	nop
	load	(r14+PW_FTX),r6
	shlq	#16,r6
	load	(r14+PW_DIR),r0
	cmpq	#1,r0
	jr	NE,bt_xw
	nop
	shlq	#10,r12			; east: (focaltx<<16) + (pos<<10)
	jr	T,bt_x
	add	r12,r6
bt_xw:					; west: (focaltx<<16) - 65536 + ((64-pos)<<10)
	shlq	#10,r22
	add	r22,r6
	moveq	#1,r0
	shlq	#16,r0
	sub	r0,r6
bt_x:
	move	r17,r7			; yint = yintbuf
	move	r7,r3
	movei	#pw_vhit,r0
	jump	T,(r0)
	sharq	#16,r3			; ytile (in the delay slot)
bt_ns:
	movei	#bt_done,r31
	cmpq	#2,r0			; south && ytilestep == 1
	jr	NE,bt_n
	nop
	cmpq	#1,r5
	jump	NE,(r31)
	nop
	jr	T,bt_sn
	nop
bt_n:
	cmpq	#0,r0			; north && ytilestep == -1
	jump	NE,(r31)
	nop
	cmpq	#1,r5
	jump	EQ,(r31)
	nop
bt_sn:					; xintbuf = xint - ((xstep*(64-pos))>>6)
	move	r8,r17
	MULN
	move	r6,r17
	sub	r23,r17
	move	r17,r0
	sharq	#16,r0
	load	(r14+PW_FTX),r23
	movei	#bt_done,r31		; again: MULN used r31
	cmp	r23,r0
	jump	NE,(r31)		; not the pushwall's back
	nop
	move	r17,r6			; xint = xintbuf
	load	(r14+PW_FTY),r7
	shlq	#16,r7
	load	(r14+PW_DIR),r0
	cmpq	#2,r0
	jr	NE,bt_yn
	nop
	shlq	#10,r12			; south: (focalty<<16) + (pos<<10)
	jr	T,bt_y
	add	r12,r7
bt_yn:					; north: (focalty<<16) - 65536 + ((64-pos)<<10)
	shlq	#10,r22
	add	r22,r7
	moveq	#1,r0
	shlq	#16,r0
	sub	r0,r7
bt_y:
	move	r6,r2
	movei	#pw_hhit,r0
	jump	T,(r0)
	sharq	#16,r2			; xtile (in the delay slot)
bt_done:
	movei	#ray_vars-4,r14
	jump	T,(r24)			; trace the column normally
	nop

; -- tile 64 in the vertical loop (and, swapped, the horizontal one) ------------
pw_horiz:
	PWSWAP
	movei	#pw_hblock-4,r14
	jr	T,pw_common
	nop
pw_vert:
	movei	#pw_block-4,r14
pw_common:
	moveq	#0,r23			; match = xtile == pwallx && (yint >>> 16) == pwally
	load	(r14+PW_X),r0
	cmp	r2,r0
	jr	NE,pv_m
	nop
	move	r7,r0
	shrq	#16,r0
	load	(r14+PW_Y),r31
	cmp	r31,r0
	jr	NE,pv_m
	nop
	moveq	#1,r23
pv_m:
	load	(r14+PW_DIR),r17
	load	(r14+PW_POS),r12
	movei	#pv_ns,r31
	btst	#0,r17
	jump	EQ,(r31)		; north / south
	nop
					; east / west: cond = east ? match : !match
	movei	#64,r22
	sub	r12,r22			; inv = 64 - pos (east)
	btst	#1,r17
	jr	EQ,pv_e
	nop
	moveq	#1,r0			; west: cond = !match, inv = pos
	xor	r0,r23
	move	r12,r22
pv_e:
	move	r23,r0			; r0 = cond
	move	r22,r12			; r12 = inv
	cmpq	#0,r0
	jr	EQ,pv_e2
	nop
	movei	#64,r22			; n = cond ? 64 - inv : inv
	sub	r12,r22
pv_e2:
	move	r9,r17
	MULN				; r23 = (ystep * n) >> 6
	add	r7,r23			; yintbuf
	move	r23,r31
	sharq	#16,r31
	move	r7,r17
	sharq	#16,r17
	cmp	r17,r31
	movei	#pw_passvert,r31
	jump	NE,(r31)		; into the next tile: pass
	nop
	move	r2,r6			; xint = (xtile<<16) - (inv<<10) + (cond ? 65536 : 0)
	shlq	#16,r6
	shlq	#10,r12
	sub	r12,r6
	shlq	#16,r0
	add	r0,r6
	move	r23,r7			; yint = yintbuf
	move	r7,r3
	movei	#pw_vhit,r0
	jump	T,(r0)
	sharq	#16,r3			; ytile (in the delay slot)

pv_ns:					; north / south: posi = south ? pos : 64-pos
	btst	#1,r17
	jr	NE,pv_s
	moveq	#0,r17			; mask: south 0 (in the delay slot)
	movei	#64,r22
	sub	r12,r22
	move	r22,r12
	moveq	#0,r17
	subq	#1,r17			; north: mask -1
pv_s:
	move	r12,r22
	shlq	#10,r22			; P = posi << 10
	move	r7,r0
	shlq	#16,r0
	shrq	#16,r0			; a = (word) yint
	move	r0,r31
	sub	r22,r31
	xor	r17,r31
	sub	r17,r31			; s * (a - P)
	movei	#pv_c2,r31
	jump	PL,(r31)
	nop
					; s * (a - P) < 0
	movei	#pv_tex,r31
	cmpq	#0,r23
	jump	EQ,(r31)		; not the pushwall's own tile: texdelta
	nop
	move	r0,r31			; if s * (a + ystep - P) < 0: pass
	add	r9,r31
	sub	r22,r31
	xor	r17,r31
	sub	r17,r31
	movei	#pw_passvert,r31
	jump	MI,(r31)
	nop
	move	r7,r31			; yint = (yint & $ffff0000) + P (- 65536 north)
	shrq	#16,r31
	shlq	#16,r31
	add	r22,r31
	shlq	#16,r17
	add	r17,r31
	move	r31,r7
	load	(r14+PW_POS),r12	; xint -= (xstep * (64-pos)) >> 6
	movei	#64,r22
	sub	r12,r22
pv_x:
	move	r8,r17
	MULN
	sub	r23,r6
	move	r6,r2
	movei	#pw_hhit,r0
	jump	T,(r0)
	sharq	#16,r2			; xtile (in the delay slot)
pv_c2:					; s * (a - P) >= 0
	cmpq	#0,r23
	jr	EQ,pv_c2b
	nop
pv_tex:					; texdelta = -P; xint = xtile << 16; ytile
	move	r2,r6
	shlq	#16,r6
	move	r7,r3
	sharq	#16,r3
	movei	#pw_vhit,r0
	movei	#pw_tex,r31
	jump	T,(r31)
	nop
pv_c2b:					; if s * (a + ystep - P) > 0: pass
	move	r0,r31
	add	r9,r31
	sub	r22,r31
	xor	r17,r31
	sub	r17,r31
	jr	MI,pv_c2c
	nop
	jr	EQ,pv_c2c
	nop
	movei	#pw_passvert,r31
	jump	T,(r31)
	nop
pv_c2c:					; yint = (yint & $ffff0000) - s * ((64-pos) << 10)
	load	(r14+PW_POS),r12
	movei	#64,r22
	sub	r12,r22
	shlq	#10,r22
	xor	r17,r22
	sub	r17,r22
	move	r7,r31
	shrq	#16,r31
	shlq	#16,r31
	sub	r22,r31
	move	r31,r7
	move	r12,r22			; xint -= (xstep * pos) >> 6
	movei	#pv_x,r31
	jump	T,(r31)
	nop

	.long
pw_block:
	dc.l	0, 0, 0, 0, 0		; x, y, dir, pos, tile
pw_back:
	dc.l	0
pw_texdelta:
	dc.l	0
	dc.l	0, 0			; focaltx, focalty
pw_hblock:
	dc.l	0, 0, 0, 0, 0		; y, x, 3-dir, pos, tile

	.long
ray_vars:
	.rept	32
	dc.l	0
	.endr

	.68000
	.data
	.long
gpu_walls_end:

; ---- textured floor and ceiling (cmd 5) ----------------------------------------
; plat_draw_floor_c() in src/host/plat_floor.c is the reference; the output
; must be identical. GPU RAM is full, so this code is assembled at ray_start
; and the 68000 copies it over the raycast after each raycast and copies the
; raycast back before the next one (src/jag/plat_jag.c). arg[0] (r2) is the
; plat_floor_t:
FL_VBUF		equ	0
FL_PITCH	equ	1
FL_VIEWWIDTH	equ	2
FL_VIEWHEIGHT	equ	3
FL_MINWH	equ	4
FL_WALLHEIGHT	equ	5
FL_VIEWX	equ	6
FL_VIEWY	equ	7
FL_VIEWSIN	equ	8
FL_VIEWCOS	equ	9
FL_HEIGHTNUM	equ	10
FL_PLANE	equ	11
FL_TEXTURES	equ	12
FL_ROWS		equ	13
FL_UNIFORM	equ	14
;
; registers: r1 y, r2 halfheight, r3 viewwidth, r4 top row, r5 bottom row,
;  r6 pitch, r7 fl_wh (wallheight >> 3 in GPU RAM), r8 plane, r9 textures, r10 gu, r11 gv, r12 du,
;  r13 dv, r14 columns left, r15 plat_floor_t, r16 &fl_wh[x], r20 255;
;  in the pixel loop r2/r3 four ceiling/floor pixels, r6/r7 their masks,
;  r22 dist / tex_step, in the pixel loop the last tile's address, r29 its
;  value, r23 top pixel, r24 bottom pixel, r25 last ceiling
;  page, r26 its texture, r27 last floor page, r28 its texture,
;  r30 fl_next, r31 fl_pix; FMUL uses r0, r17-r21

	.68000
	.data
	.phrase				; 8-byte aligned (copied by the Blitter)
gpu_floor:
	.gpu
	.org	ray_start

	move	r2,r15
	load	(r15+FL_VIEWHEIGHT),r2
	shrq	#1,r2			; halfheight
	load	(r15+FL_MINWH),r1
	sharq	#3,r1			; y0 = min_wallheight >> 3
	movei	#fl_exit,r31
	cmp	r1,r2			; halfheight - y0
	jump	MI,(r31)		; view obscured by walls
	nop
	cmpq	#0,r1
	jr	NE,fl_y0
	nop
	moveq	#1,r1			; no division by zero
fl_y0:
	load	(r15+FL_PITCH),r6
	load	(r15+FL_VIEWWIDTH),r3
	load	(r15+FL_WALLHEIGHT),r7
	load	(r15+FL_PLANE),r8
	load	(r15+FL_TEXTURES),r9
	move	r2,r5			; bottom = vbuf + pitch * (halfheight + y0)
	add	r1,r5
	mult	r6,r5
	move	r2,r4			; top = vbuf + pitch * (halfheight - y0 - 1)
	sub	r1,r4
	subq	#1,r4
	mult	r6,r4			; (unused when y0 == halfheight)
	load	(r15+FL_VBUF),r0
	add	r0,r5
	add	r0,r4
	movei	#fl_general,r31		; one texture pair for the whole level?
	load	(r15+FL_UNIFORM),r0
	move	r0,r17
	shrq	#8,r17			; ceiling page
	jump	EQ,(r31)
	nop
	shlq	#24,r0
	shrq	#24,r0			; floor page
	jump	EQ,(r31)
	nop
	shlq	#2,r17			; fast path: the two textures
	add	r9,r17
	load	(r17),r26
	shlq	#2,r0
	add	r9,r0
	load	(r0),r28
	movei	#fl_fast,r30
	movei	#fl_row,r0
	jump	T,(r0)
	nop

fl_general:				; per-tile textures, wall test
	moveq	#0,r25
	not	r25			; last pages: none
	move	r25,r27
	movei	#fl_wh,r16		; wallheight[x] >> 3 into GPU RAM (fast to
	move	r3,r14			; read for every pixel)
fl_whcopy:
	load	(r7),r0
	addq	#4,r7
	sharq	#3,r0
	store	r0,(r16)
	subq	#1,r14
	jr	NE,fl_whcopy
	addq	#4,r16			; (delay slot)
	movei	#fl_gen,r30

; one row's start: r10 gu, r11 gv, r12 du, r13 dv, r14 viewwidth, as in the C
; version; returns to r30
fl_row:
	load	(r15+FL_VIEWHEIGHT),r2
	shrq	#1,r2
	movei	#fl_exit,r31
	cmp	r2,r1			; y - halfheight
	jump	PL,(r31)		; all rows done
	nop
	load	(r15+FL_ROWS),r0	; dist, tex_step = rows[y] (no GPU divisions)
	move	r1,r18
	shlq	#3,r18
	add	r18,r0
	load	(r0),r18		; dist
	addq	#4,r0
	load	(r0),r29		; tex_step
	move	r18,r22
	load	(r15+FL_VIEWCOS),r19	; gu = viewx + FixedMul(dist, viewcos)
	FMUL
	load	(r15+FL_VIEWX),r10
	add	r17,r10
	move	r22,r18			; gv = -viewy + FixedMul(dist, viewsin)
	load	(r15+FL_VIEWSIN),r19
	FMUL
	load	(r15+FL_VIEWY),r11
	neg	r11
	add	r17,r11
	move	r29,r18			; du = FixedMul(tex_step, viewsin)
	move	r29,r22
	load	(r15+FL_VIEWSIN),r19
	FMUL
	move	r17,r12
	move	r22,r18			; dv = -FixedMul(tex_step, viewcos)
	load	(r15+FL_VIEWCOS),r19
	FMUL
	move	r17,r13
	neg	r13
	load	(r15+FL_VIEWWIDTH),r14
	move	r14,r0			; n = viewwidth / 2
	shrq	#1,r0
	move	r0,r19			; gu -= n * du (32 bits: low half
	mult	r12,r19			; unsigned, high half signed)
	move	r12,r21
	sharq	#16,r21
	imult	r0,r21
	shlq	#16,r21
	add	r21,r19
	sub	r19,r10
	move	r0,r19			; gv -= n * dv
	mult	r13,r19
	move	r13,r21
	sharq	#16,r21
	imult	r0,r21
	shlq	#16,r21
	add	r21,r19
	sub	r19,r11
	jump	T,(r30)
	nop

; ---- fast path: one floor and one ceiling texture, no wall test (the walls
; are drawn afterwards and cover exactly the pixels the C version skips).
; r11 holds ~gv, so (~gv >> 10) & 63 = 63 - v and (~gv >> 16) & 63 = cury.
.macro FPIX
	move	r10,r17
	shrq	#4,r17
	and	r20,r17			; u << 6
	move	r11,r18
	shlq	#16,r18
	shrq	#26,r18			; 63 - v
	or	r18,r17			; texoffs
	move	r26,r18
	add	r17,r18
	loadb	(r18),r18		; ceiling texel
	add	r28,r17
	loadb	(r17),r17		; floor texel
	shlq	#8,r2
	or	r18,r2
	shlq	#8,r3
	or	r17,r3
	add	r12,r10			; gu += du
	add	r13,r11			; ~gv -= dv
.endm

; FLOOR_HALF (default; make FLOORHALF=0 for full resolution): half horizontal resolution, one texel for
; every two pixels (the left one's), stepping 2 * du per sample.
.macro FPIX2
	move	r10,r17
	shrq	#4,r17
	and	r20,r17			; u << 6
	move	r11,r18
	shlq	#16,r18
	shrq	#26,r18			; 63 - v
	or	r18,r17			; texoffs
	move	r26,r18
	add	r17,r18
	loadb	(r18),r18		; ceiling texel
	add	r28,r17
	loadb	(r17),r17		; floor texel
	move	r18,r19
	shlq	#8,r19
	or	r19,r18			; doubled
	move	r17,r19
	shlq	#8,r19
	or	r19,r17
	shlq	#16,r2
	or	r18,r2
	shlq	#16,r3
	or	r17,r3
	add	r12,r10			; gu += 2 du
	add	r13,r11			; ~gv -= 2 dv
.endm

fl_fast:
	not	r11
	neg	r13
	movei	#$FC0,r20
	move	r4,r23
	move	r5,r24
	shrq	#2,r14			; groups of four pixels
	movei	#fl_fpix,r31
.if ^^defined FLOOR_HALF
	shlq	#1,r12
	shlq	#1,r13
fl_fpix:
	FPIX2
	FPIX2
.else
fl_fpix:
	FPIX
	FPIX
	FPIX
	FPIX
.endif
	store	r2,(r23)
	addq	#4,r23
	store	r3,(r24)
	subq	#1,r14
	jump	NE,(r31)
	addq	#4,r24			; (delay slot)
	load	(r15+FL_PITCH),r0	; next rows
	add	r0,r5
	sub	r0,r4
	addq	#1,r1
	movei	#fl_fast,r30
	movei	#fl_row,r0
	jump	T,(r0)
	nop

; ---- general path ----------------------------------------------------------
fl_gen:
	movei	#255,r20
	movei	#fl_wh,r16
	move	r4,r23
	move	r5,r24
	moveq	#0,r22			; last tile address: none
	moveq	#0,r6			; masks: nothing drawn yet
	moveq	#0,r7
	movei	#fl_next,r30
	movei	#fl_pix,r31

; four pixels are collected in r2 (ceiling) and r3 (floor), with masks of the
; bytes drawn in r6 and r7, and written as one longword (merged with the
; screen where only some bytes are drawn)
fl_pix:
	shlq	#8,r2
	shlq	#8,r3
	shlq	#8,r6
	shlq	#8,r7
	load	(r16),r0		; wallheight[x] >> 3 <= y?
	cmp	r0,r1			; y - (wallheight[x] >> 3)
	jump	MI,(r30)		; covered by a wall
	nop
	move	r11,r17			; cury = (-(gv >> 16) - 1) & 63, * 64
	not	r17
	shlq	#10,r17
	shrq	#20,r17
	move	r10,r18			; curx = (gu >> 16) & 63
	shlq	#10,r18
	shrq	#26,r18
	add	r18,r17
	add	r17,r17
	add	r8,r17
	cmp	r17,r22			; same tile as the last pixel?
	jr	EQ,fl_tile
	nop
	move	r17,r22
	loadw	(r17),r29		; curtex = plane[cury][curx]
fl_tile:
	move	r29,r17
	cmpq	#0,r17
	jump	EQ,(r30)
	nop
	move	r10,r18			; texoffs = (u << 6) + 63 - v
	shlq	#16,r18
	shrq	#26,r18			; u = (gu >> 10) & 63
	shlq	#6,r18
	move	r11,r19
	shlq	#16,r19
	shrq	#26,r19			; v = (gv >> 10) & 63
	sub	r19,r18
	addq	#31,r18
	addq	#32,r18
	move	r17,r19
	shrq	#8,r19			; ceiling page
	jr	EQ,fl_bot
	nop
	cmp	r19,r25
	jr	EQ,fl_tok
	nop
	move	r19,r25
	shlq	#2,r19
	add	r9,r19
	load	(r19),r26
fl_tok:
	move	r26,r19
	add	r18,r19
	loadb	(r19),r19
	or	r20,r6
	or	r19,r2
fl_bot:
	shlq	#24,r17
	shrq	#24,r17			; floor page
	jump	EQ,(r30)
	nop
	cmp	r17,r27
	jr	EQ,fl_bok
	nop
	move	r17,r27
	shlq	#2,r17
	add	r9,r17
	load	(r17),r28
fl_bok:
	move	r28,r17
	add	r18,r17
	loadb	(r17),r17
	or	r20,r7
	or	r17,r3
fl_next:
	add	r12,r10			; gu += du
	add	r13,r11			; gv += dv
	addq	#4,r16
	subq	#1,r14
	move	r14,r0
	shlq	#30,r0
	jump	NE,(r31)		; not the 4th pixel yet
	nop
	cmpq	#0,r6			; write the ceiling longword
	jr	EQ,fl_wbot
	not	r6			; (delay slot) bytes not drawn
	cmpq	#0,r6
	jr	EQ,fl_tstore		; all drawn
	nop
	load	(r23),r0
	and	r6,r0
	or	r0,r2
fl_tstore:
	store	r2,(r23)
fl_wbot:
	cmpq	#0,r7			; the floor longword
	jr	EQ,fl_wdone
	not	r7
	cmpq	#0,r7
	jr	EQ,fl_bstore
	nop
	load	(r24),r0
	and	r7,r0
	or	r0,r3
fl_bstore:
	store	r3,(r24)
fl_wdone:
	addq	#4,r23
	addq	#4,r24
	moveq	#0,r6
	moveq	#0,r7
	cmpq	#0,r14
	jump	NE,(r31)
	nop
	load	(r15+FL_PITCH),r0	; next rows
	add	r0,r5
	sub	r0,r4
	addq	#1,r1
	movei	#fl_gen,r30
	movei	#fl_row,r0
	jump	T,(r0)
	nop

fl_exit:
	movei	#$F03FFC,r0
	load	(r0),r14
	moveq	#0,r0
	store	r0,(r14)		; cmd = 0: finished
	movei	#gpu_start,r0
	jump	T,(r0)
	nop

	.long
fl_code_end:
fl_wh		equ	fl_code_end	; [viewwidth] longs, not copied in: the
fl_wh_end	equ	fl_wh+1280	; 68000 copies the raycast back up to here

	.68000
	.data
	.long
gpu_floor_end:
