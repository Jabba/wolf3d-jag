/* Linker script for Jaguar cartridge images (.j64).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * ROM ($800000, up to 6 MB):
 *   $800000  cartridge header read by the boot ROM: $800400 = ROM bus config,
 *            $800404 = entry point (a real cart also needs the encrypted
 *            boot header, step 19)
 *   $802000  68000 code + rodata (incl. GPU/DSP code blobs)
 *   ...      .pak: the asset pack (build/assets-be.pak), 8-byte aligned,
 *            symbols __pak_start / __pak_end
 *   ...      .data load image (copied to RAM by crt0)
 *
 * RAM (2 MB DRAM at $000000):
 *   $000000-$003FFF  68000 vectors, boot ROM use
 *   $004000-...      .data, .bss, then the heap (__heap_start)
 *   (step 07/09)     framebuffers, level cache, sound buffers below the stack
 *   $200000          initial stack pointer (grows down)
 */

OUTPUT_FORMAT("elf32-m68k")
ENTRY(_start)

MEMORY
{
    rom (rx)  : ORIGIN = 0x800000, LENGTH = 6M
    ram (rwx) : ORIGIN = 0x004000, LENGTH = 0x200000 - 0x4000
}

__vectors   = 0x000000;
__stack_top = 0x200000;
__heap_end  = __stack_top - 0x10000;     /* 64 KB for the stack */

SECTIONS
{
    .header 0x800000 : {
        . = 0x400;
        LONG(0x04040404)        /* 32-bit ROM, slowest timing */
        LONG(_start)
        . = 0x2000;
    } > rom

    .text : {
        KEEP(*(.text.start))
        *(.text .text.*)
        *(.rodata .rodata.*)
        . = ALIGN(8);
    } > rom

    .pak : ALIGN(8) {
        __pak_start = .;
        KEEP(*(.pak))
        __pak_end = .;
        . = ALIGN(8);
    } > rom

    .data : ALIGN(8) {
        __data_start = .;
        *(.data .data.*)
        . = ALIGN(8);
        __data_end = .;
    } > ram AT > rom
    __data_load = LOADADDR(.data);

    .bss (NOLOAD) : ALIGN(8) {
        __bss_start = .;
        *(.bss .bss.* COMMON)
        . = ALIGN(8);
        __bss_end = .;
    } > ram

    __heap_start = .;

    /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) }
}
