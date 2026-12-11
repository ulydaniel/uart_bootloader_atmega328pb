#include <avr/io.h>              /* PORTB/DDRB and USART register names */
#include <avr/wdt.h>             /* wdt_disable used before jumping to bootloader */
#include <util/delay.h>          /* _delay_ms for the LED blink period */

#ifndef F_CPU
#define F_CPU 16000000UL         /* Default 16 MHz clock if not set by the build */
#endif

#define BOOTLOADER_START 0x7000U /* Absolute flash address where the bootloader image lives */

/* Minimal TX-only UART0 setup so the demo app could print if extended later. */
static void uart0_init(void)
{
    /* Same UBRR rounding formula as the bootloader UART driver (115200 @ 16 MHz) */
    uint16_t ubrr = (uint16_t)((F_CPU + 8UL * 115200UL) / (16UL * 115200UL) - 1UL);
    UBRR0H = (uint8_t)(ubrr >> 8); /* Baud divisor high byte */
    UBRR0L = (uint8_t)ubrr;      /* Baud divisor low byte */
    UCSR0A = 0;                  /* Normal speed mode (U2X cleared) */
    UCSR0B = (1 << TXEN0);       /* Enable transmitter only (no RX needed for blink demo) */
    UCSR0C = (1 << UCSZ01) | (1 << UCSZ00); /* 8 data bits, async USART */
}

/* Optional: call after disabling interrupts and volatile peripherals. */
static void enter_bootloader(void)
{
    cli();                       /* Stop interrupts before transferring control */
    MCUSR = 0;                   /* Clear reset-status flags so bootloader starts clean */
    wdt_disable();               /* Ensure WDT cannot fire during the hand-off */
    ((void (*)(void))BOOTLOADER_START)(); /* Jump to bootloader reset vector at 0x7000 */
}

/* Demo application: blink PB5 (Arduino LED) forever after optional bootloader hook. */
int main(void)
{
    DDRB |= (1 << DDB5);         /* Configure PB5 as output for the status LED */
    uart0_init();                /* Initialize UART0 (available for future debug prints) */

    (void)enter_bootloader;      /* Keep enter_bootloader linked but unused in this demo */

    for (;;) {                   /* Infinite main loop — typical bare-metal app */
        PORTB ^= (1 << PORTB5);  /* Toggle LED pin to show the application is running */
        _delay_ms(200);          /* ~200 ms between toggles → ~2.5 Hz blink */
    }
}
