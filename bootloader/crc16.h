#ifndef CRC16_H                  /* Include guard: prevent double inclusion of this header */
#define CRC16_H                  /* Mark CRC16_H as defined for subsequent includes */

#include <stdint.h>              /* Fixed-width types: uint8_t, uint16_t */

/* CRC-16-CCITT (poly 0x1021, init 0xFFFF), reflected input/output variant (XMODEM-style). */
uint16_t crc16_ccitt_update(uint16_t crc, uint8_t data); /* Update CRC with one byte */
uint16_t crc16_ccitt_block(const uint8_t *buf, uint16_t len); /* CRC over a whole buffer */

#endif                           /* End of include guard CRC16_H */
