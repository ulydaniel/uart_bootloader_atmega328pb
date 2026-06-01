/*
 * Application image: first 28 KiB of flash (0x0000 .. 0x6FFF).
 * Bootloader occupies last 4 KiB (0x7000 .. 0x7FFF) — set BOOTSZ/BOOTRST fuses accordingly.
 */

MEMORY
{
    rom (rx)  : ORIGIN = 0x00000000, LENGTH = 0x7000
    ram (rw!x) : ORIGIN = 0x00800100, LENGTH = 0x00000800
}

SECTIONS
{
    .text : {
        KEEP(*(.vectors))
        KEEP(*(.init0))
        KEEP(*(.init1))
        KEEP(*(.init2))
        KEEP(*(.init3))
        KEEP(*(.init4))
        KEEP(*(.init5))
        KEEP(*(.init6))
        KEEP(*(.init7))
        KEEP(*(.init8))
        KEEP(*(.init9))
        *(.text)
        *(.text.*)
        *(.gnu.linkonce.t.*)
        . = ALIGN(2);
        *(.rodata)
        *(.rodata.*)
        . = ALIGN(2);
        _etext = .;
    } > rom

    .data : AT (_etext)
    {
        PROVIDE (__data_start = .);
        *(.data)
        *(.data.*)
        . = ALIGN(2);
        PROVIDE (__data_end = .);
    } > ram

    .bss :
    {
        PROVIDE (__bss_start = .);
        *(.bss)
        *(.bss.*)
        *(COMMON)
        . = ALIGN(2);
        PROVIDE (__bss_end = .);
    } > ram

    __data_load_start = LOADADDR(.data);
}
