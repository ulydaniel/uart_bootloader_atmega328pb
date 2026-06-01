#include "uart.h"

#include <avr/io.h>

void uart_init(uint32_t f_cpu, uint32_t baud)
{
    (void)f_cpu;
    uint16_t ubrr = (uint16_t)((f_cpu + 8UL * baud) / (16UL * baud) - 1UL);
    UBRR0H = (uint8_t)(ubrr >> 8);
    UBRR0L = (uint8_t)ubrr;
    UCSR0A = 0;
    UCSR0B = (1 << RXEN0) | (1 << TXEN0);
    UCSR0C = (1 << UCSZ01) | (1 << UCSZ00);
}

void uart_tx_byte(uint8_t b)
{
    while (!(UCSR0A & (1 << UDRE0))) {
        ;
    }
    UDR0 = b;
}

void uart_tx_bytes(const uint8_t *p, uint8_t len)
{
    for (uint8_t i = 0; i < len; i++) {
        uart_tx_byte(p[i]);
    }
}

uint8_t uart_rx_available(void)
{
    return (UCSR0A & (1 << RXC0)) != 0;
}

uint8_t uart_rx_byte(void)
{
    while (!uart_rx_available()) {
        ;
    }
    return UDR0;
}

void uart_flush_rx(void)
{
    while (uart_rx_available()) {
        (void)UDR0;
    }
}
