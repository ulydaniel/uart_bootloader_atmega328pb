/*
 * Bootloader image: last 4 KiB of flash on ATmega328PB (32 KiB total).
 */

MEMORY                               /* Physical memories available to this link */
{
    /* Bootloader ROM window: 0x7000..0x7FFF (4 KiB) — matches BOOTSZ fuse setting */
    rom (rx)  : ORIGIN = 0x00007000, LENGTH = 0x00001000
    /* Same 2 KiB internal SRAM mapping used by the application linker script */
    ram (rw!x) : ORIGIN = 0x00800100, LENGTH = 0x00000800
}

SECTIONS                             /* Layout of bootloader ELF sections */
{
    .text : {                        /* Code + constants placed in the high flash region */
        KEEP(*(.vectors))            /* Bootloader's own vectors at 0x7000 when BOOTRST set */
        KEEP(*(.init0))              /* Preserve CRT startup pieces against --gc-sections */
        KEEP(*(.init1))
        KEEP(*(.init2))
        KEEP(*(.init3))
        KEEP(*(.init4))
        KEEP(*(.init5))
        KEEP(*(.init6))
        KEEP(*(.init7))
        KEEP(*(.init8))
        KEEP(*(.init9))
        *(.text)                     /* Bootloader C functions */
        *(.text.*)
        *(.gnu.linkonce.t.*)
        . = ALIGN(2);                /* Word-align before constants */
        *(.rodata)
        *(.rodata.*)
        . = ALIGN(2);
        _etext = .;                  /* End of code/constants in bootloader flash */
    } > rom

    .data : AT (_etext)              /* Initialized globals: RAM VMA, flash LMA after text */
    {
        PROVIDE (__data_start = .);
        *(.data)
        *(.data.*)
        . = ALIGN(2);
        PROVIDE (__data_end = .);
    } > ram

    .bss :                           /* Zeroed RAM used by bootloader */
    {
        PROVIDE (__bss_start = .);
        *(.bss)
        *(.bss.*)
        *(COMMON)
        . = ALIGN(2);
        PROVIDE (__bss_end = .);
    } > ram

    __data_load_start = LOADADDR(.data); /* Where CRT0 copies .data from in flash */
}
