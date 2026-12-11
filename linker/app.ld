/*
 * Application image: first 28 KiB of flash (0x0000 .. 0x6FFF).
 * Bootloader occupies last 4 KiB (0x7000 .. 0x7FFF) — set BOOTSZ/BOOTRST fuses accordingly.
 */

MEMORY                               /* Describe physical memories the linker may use */
{
    /* Program flash for the app: starts at 0, length 0x7000 (28 KiB) */
    rom (rx)  : ORIGIN = 0x00000000, LENGTH = 0x7000
    /* SRAM on AVR: 0x800100 is linker-space address for internal SRAM (0x0100 physical) */
    ram (rw!x) : ORIGIN = 0x00800100, LENGTH = 0x00000800 /* 2 KiB RAM on ATmega328PB */
}

SECTIONS                             /* Map input sections into output memory regions */
{
    .text : {                        /* Executable code and read-only constants in flash */
        KEEP(*(.vectors))            /* Interrupt/reset vectors — must not be GC'd away */
        KEEP(*(.init0))              /* avr-libc early init stages (must stay in order) */
        KEEP(*(.init1))
        KEEP(*(.init2))
        KEEP(*(.init3))
        KEEP(*(.init4))
        KEEP(*(.init5))
        KEEP(*(.init6))
        KEEP(*(.init7))
        KEEP(*(.init8))
        KEEP(*(.init9))
        *(.text)                     /* Normal compiled functions */
        *(.text.*)                   /* Per-function sections from -ffunction-sections */
        *(.gnu.linkonce.t.*)         /* Legacy linkonce text sections */
        . = ALIGN(2);                /* AVR instructions are 16-bit aligned */
        *(.rodata)                   /* Const data that lives in flash */
        *(.rodata.*)
        . = ALIGN(2);
        _etext = .;                  /* Symbol marking end of text/rodata in flash */
    } > rom                          /* Place this output section in the rom region */

    .data : AT (_etext)              /* Initialized data: VMA in RAM, LMA after text in flash */
    {
        PROVIDE (__data_start = .);  /* Start of .data in RAM (startup copies from LMA) */
        *(.data)
        *(.data.*)
        . = ALIGN(2);
        PROVIDE (__data_end = .);    /* End of .data in RAM */
    } > ram                          /* Runtime address is in SRAM */

    .bss :                           /* Zero-initialized / uninitialized data in RAM */
    {
        PROVIDE (__bss_start = .);   /* Startup clears from here... */
        *(.bss)
        *(.bss.*)
        *(COMMON)                    /* Uninitialized commons from C */
        . = ALIGN(2);
        PROVIDE (__bss_end = .);     /* ...to here */
    } > ram

    __data_load_start = LOADADDR(.data); /* Flash address of .data init image for CRT0 */
}
