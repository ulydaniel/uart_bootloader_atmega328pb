#ifndef UART_H                   /* Include guard start */
#define UART_H                   /* Define once so nested includes are safe */

#include <stdint.h>              /* Integer types for baud, bytes, lengths */

void uart_init(uint32_t f_cpu, uint32_t baud); /* Set up USART0 for async 8N1 */
void uart_tx_byte(uint8_t b);    /* Send one byte (blocking) */
void uart_tx_bytes(const uint8_t *p, uint8_t len); /* Send a byte array */
uint8_t uart_rx_available(void); /* 1 if a received byte is ready */
uint8_t uart_rx_byte(void);      /* Wait for and return one received byte */
void uart_flush_rx(void);        /* Drop any pending RX data */

#endif                           /* Include guard end */
