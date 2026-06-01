#include "flash.h"

#include <avr/io.h>
#include <avr/boot.h>
#include <avr/interrupt.h>
#include <avr/pgmspace.h>

static void wait_rww(void)
{
    boot_spm_busy_wait();
}

void flash_erase_application_page(uint16_t page_byte_addr)
{
    uint8_t s = SREG;
    cli();
    eeprom_busy_wait();
    boot_page_erase(page_byte_addr);
    wait_rww();
    boot_rww_enable();
    SREG = s;
}

void flash_write_application_page(uint16_t page_byte_addr, const uint8_t *data)
{
    uint8_t s = SREG;
    cli();
    eeprom_busy_wait();

    boot_page_erase(page_byte_addr);
    wait_rww();

    for (uint16_t off = 0; off < FLASH_PAGE_SIZE; off += 2) {
        uint16_t w = (uint16_t)data[off] | ((uint16_t)data[off + 1] << 8);
        boot_page_fill(page_byte_addr + off, w);
        wait_rww();
    }

    boot_page_write(page_byte_addr);
    wait_rww();
    boot_rww_enable();
    SREG = s;
}

uint8_t flash_verify_page(uint16_t page_byte_addr, const uint8_t *data)
{
    for (uint16_t i = 0; i < FLASH_PAGE_SIZE; i++) {
        uint8_t mem = pgm_read_byte_near((uint16_t)(page_byte_addr + i));
        if (mem != data[i]) {
            return 0;
        }
    }
    return 1;
}
