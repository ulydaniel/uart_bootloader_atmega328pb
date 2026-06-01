#ifndef CRC16_H
#define CRC16_H

#include <stdint.h>

/* CRC-16-CCITT (poly 0x1021, init 0xFFFF), reflected input/output variant (XMODEM-style). */
uint16_t crc16_ccitt_update(uint16_t crc, uint8_t data);
uint16_t crc16_ccitt_block(const uint8_t *buf, uint16_t len);

#endif
