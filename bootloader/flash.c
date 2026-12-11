#include "flash.h"               /* FLASH_PAGE_SIZE and public flash API prototypes */

#include <avr/io.h>              /* SREG and other MCU register definitions */
#include <avr/boot.h>            /* boot_page_erase / fill / write / rww_enable SPM helpers */
#include <avr/interrupt.h>       /* cli() — disable interrupts during SPM sequences */
#include <avr/pgmspace.h>        /* pgm_read_byte_near — read programmed flash for verify */

/* Wait until Store Program Memory (SPM) hardware finishes the current operation. */
static void wait_rww(void)
{
    boot_spm_busy_wait();        /* Spin until SPMEN clears (erase/write complete) */
}

/* Erase one 128-byte flash page at page_byte_addr (must be page-aligned). */
void flash_erase_application_page(uint16_t page_byte_addr)
{
    uint8_t s = SREG;            /* Save interrupt-enable flag and other SREG bits */
    cli();                       /* SPM must run with interrupts disabled */
    eeprom_busy_wait();          /* EEPROM and SPM share timing; wait if EEPROM busy */
    boot_page_erase(page_byte_addr); /* Issue page-erase SPM for this byte address */
    wait_rww();                  /* Wait for erase to finish before re-enabling RWW */
    boot_rww_enable();           /* Re-enable Read-While-Write section for normal fetches */
    SREG = s;                    /* Restore previous interrupt state */
}

/* Erase then program one full page from data[0..FLASH_PAGE_SIZE-1]. */
void flash_write_application_page(uint16_t page_byte_addr, const uint8_t *data)
{
    uint8_t s = SREG;            /* Save SREG (including global interrupt enable) */
    cli();                       /* Critical section for the whole erase/fill/write */
    eeprom_busy_wait();          /* Ensure EEPROM is idle before starting SPM */

    boot_page_erase(page_byte_addr); /* Erase target page first (AVR flash is erase-then-write) */
    wait_rww();                  /* Wait until erase completes */

    for (uint16_t off = 0; off < FLASH_PAGE_SIZE; off += 2) { /* Flash is filled in words */
        /* Pack little-endian word: low byte then high byte from the host buffer */
        uint16_t w = (uint16_t)data[off] | ((uint16_t)data[off + 1] << 8);
        boot_page_fill(page_byte_addr + off, w); /* Load temporary page buffer at this offset */
        wait_rww();              /* Wait after each fill (safe on all AVR cores) */
    }

    boot_page_write(page_byte_addr); /* Commit temporary buffer into the flash page */
    wait_rww();                  /* Wait for write to complete */
    boot_rww_enable();           /* Allow code fetch from the RWW section again */
    SREG = s;                    /* Restore interrupts to prior state */
}

/* Compare FLASH_PAGE_SIZE bytes in flash against data[]; return 1 if identical. */
uint8_t flash_verify_page(uint16_t page_byte_addr, const uint8_t *data)
{
    for (uint16_t i = 0; i < FLASH_PAGE_SIZE; i++) { /* Byte-by-byte read-back compare */
        uint8_t mem = pgm_read_byte_near((uint16_t)(page_byte_addr + i)); /* Flash byte */
        if (mem != data[i]) {    /* Mismatch means program/verify failed */
            return 0;            /* Report failure to caller */
        }
    }
    return 1;                    /* Entire page matches the expected data */
}
