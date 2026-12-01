/* The asset pack, placed in ROM by rom.ld. PAKFILE is set by the Makefile.
 * SPDX-License-Identifier: GPL-2.0-or-later */
	.section .pak,"a"
	.balign	8
	.incbin	PAKFILE
