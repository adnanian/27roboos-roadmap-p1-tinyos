/* linker.ld - decides where each part of the kernel sits in memory.
 *
 * Normally the operating system chooses this for you. We are the operating
 * system, so we choose. */

ENTRY(_start)                   /* the first instruction to run, in boot.s */

SECTIONS
{
    . = 1M;                     /* "." is the current address. Below 1 MiB lives
                                   old PC hardware, such as the screen memory. */

    .text : {
        KEEP(*(.multiboot))     /* first, so it is within the first 8 KiB */
        *(.text .text.*)        /* machine code */
    }

    .rodata : ALIGN(4K) { *(.rodata .rodata.*) }        /* constants, strings */
    .data   : ALIGN(4K) { *(.data .data.*) }            /* variables with a value */
    .bss    : ALIGN(4K) { *(COMMON) *(.bss .bss.*) }    /* zeros, and the stack */

    /DISCARD/ : { *(.comment) *(.eh_frame) *(.note .note.*) }
}
