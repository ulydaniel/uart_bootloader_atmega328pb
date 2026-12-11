#include "uart.h"                /* Public UART API declared in the matching header */

#include <avr/io.h>              /* UBRR0, UCSR0A/B/C, UDR0 register definitions */

/* Configure USART0 for 8N1 async at the requested baud using f_cpu as clock reference. */
void uart_init(uint32_t f_cpu, uint32_t baud)
{
    (void)f_cpu;                 /* Keep parameter used if compiler warns when inlined oddly */
    /* UBRR = round(f_cpu / (16 * baud) - 1); +8*baud biases toward nearest integer */
    uint16_t ubrr = (uint16_t)((f_cpu + 8UL * baud) / (16UL * baud) - 1UL);
    UBRR0H = (uint8_t)(ubrr >> 8); /* High byte of baud-rate divisor */
    UBRR0L = (uint8_t)ubrr;      /* Low byte of baud-rate divisor */
    UCSR0A = 0;                  /* Clear status; U2X double-speed left off (normal /16 mode) */
    UCSR0B = (1 << RXEN0) | (1 << TXEN0); /* Enable receiver and transmitter */
    UCSR0C = (1 << UCSZ01) | (1 << UCSZ00); /* 8 data bits, no parity, 1 stop (8N1) */
}

/* Blocking transmit of a single byte on USART0. */
void uart_tx_byte(uint8_t b)
{
    while (!(UCSR0A & (1 << UDRE0))) { /* Wait until data register empty (ready for next byte) */
        ;                        /* Busy-wait — bootloader is single-threaded */
    }
    UDR0 = b;                    /* Writing UDR starts the hardware shift-out */
}

/* Transmit len bytes from buffer p in order. */
void uart_tx_bytes(const uint8_t *p, uint8_t len)
{
    for (uint8_t i = 0; i < len; i++) { /* Walk each byte of the buffer */
        uart_tx_byte(p[i]);      /* Send one byte (blocks until accepted by UART) */
    }
}

/* Non-blocking: return 1 if at least one received byte is waiting in UDR0. */
uint8_t uart_rx_available(void)
{
    return (UCSR0A & (1 << RXC0)) != 0; /* RXC0 set when receive complete flag is true */
}

/* Blocking receive: wait for a byte, then return it. */
uint8_t uart_rx_byte(void)
{
    while (!uart_rx_available()) { /* Spin until hardware has a byte */
        ;
    }
    return UDR0;                 /* Reading UDR clears RXC0 and returns the data */
}

/* Discard all bytes currently pending in the receive register / FIFO. */
void uart_flush_rx(void)
{
    while (uart_rx_available()) { /* Keep reading while RXC0 stays set */
        (void)UDR0;              /* Read and ignore — clears stale/noise bytes */
    }
}
