#ifndef FLASH_H
#define FLASH_H

#include <stdint.h>

#define FLASH_PAGE_SIZE 128

/* Byte address of first page in application region (after reserved vectors). */
void flash_erase_application_page(uint16_t page_byte_addr);
void flash_write_application_page(uint16_t page_byte_addr, const uint8_t *data);
uint8_t flash_verify_page(uint16_t page_byte_addr, const uint8_t *data);

#endif
