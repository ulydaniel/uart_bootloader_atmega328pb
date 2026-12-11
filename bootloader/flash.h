#ifndef FLASH_H                  /* Include guard start */
#define FLASH_H                  /* Prevent redefinition if included twice */

#include <stdint.h>              /* uint8_t / uint16_t used in prototypes */

#define FLASH_PAGE_SIZE 128      /* ATmega328PB SPM page size in bytes */

/* Byte address of first page in application region (after reserved vectors). */
void flash_erase_application_page(uint16_t page_byte_addr); /* Erase one app flash page */
void flash_write_application_page(uint16_t page_byte_addr, const uint8_t *data); /* Program page */
uint8_t flash_verify_page(uint16_t page_byte_addr, const uint8_t *data); /* Read-back compare */

#endif                           /* Include guard end */
