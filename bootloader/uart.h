#ifndef UART_H
#define UART_H

#include <stdint.h>

void uart_init(uint32_t f_cpu, uint32_t baud);
void uart_tx_byte(uint8_t b);
void uart_tx_bytes(const uint8_t *p, uint8_t len);
uint8_t uart_rx_available(void);
uint8_t uart_rx_byte(void);
void uart_flush_rx(void);

#endif
