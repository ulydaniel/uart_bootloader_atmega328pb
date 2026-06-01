#include <avr/io.h>
#include <avr/wdt.h>
#include <util/delay.h>

#ifndef F_CPU
#define F_CPU 16000000UL
#endif

#define BOOTLOADER_START 0x7000U

static void uart0_init(void)
{
    uint16_t ubrr = (uint16_t)((F_CPU + 8UL * 115200UL) / (16UL * 115200UL) - 1UL);
    UBRR0H = (uint8_t)(ubrr >> 8);
    UBRR0L = (uint8_t)ubrr;
    UCSR0A = 0;
    UCSR0B = (1 << TXEN0);
    UCSR0C = (1 << UCSZ01) | (1 << UCSZ00);
}

/* Optional: call after disabling interrupts and volatile peripherals. */
static void enter_bootloader(void)
{
    cli();
    MCUSR = 0;
    wdt_disable();
    ((void (*)(void))BOOTLOADER_START)();
}

int main(void)
{
    DDRB |= (1 << DDB5);
    uart0_init();

    (void)enter_bootloader;

    for (;;) {
        PORTB ^= (1 << PORTB5);
        _delay_ms(200);
    }
}
