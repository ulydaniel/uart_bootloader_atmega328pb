#include "crc16.h"               /* Declarations for the CRC helpers defined below */

/* Fold one data byte into a running CRC-16-CCITT (poly 0x1021) value. */
uint16_t crc16_ccitt_update(uint16_t crc, uint8_t data)
{
    crc ^= (uint16_t)data << 8;  /* Mix the new byte into the high half of the CRC */
    for (uint8_t i = 0; i < 8; i++) { /* Process each of the 8 bits of that byte */
        if (crc & 0x8000) {      /* If MSB is set, a poly reduction is required */
            crc = (crc << 1) ^ 0x1021; /* Shift left and XOR with CCITT polynomial */
        } else {
            crc <<= 1;           /* Otherwise just shift; no XOR this bit */
        }
    }
    return crc;                  /* Updated CRC after consuming one byte */
}

/* Compute CRC-16-CCITT over an entire buffer, starting from init value 0xFFFF. */
uint16_t crc16_ccitt_block(const uint8_t *buf, uint16_t len)
{
    uint16_t crc = 0xFFFF;       /* Standard CCITT / XMODEM-style initial value */
    for (uint16_t i = 0; i < len; i++) { /* Walk every byte in the buffer */
        crc = crc16_ccitt_update(crc, buf[i]); /* Update CRC with this byte */
    }
    return crc;                  /* Final CRC covering all len bytes */
}
