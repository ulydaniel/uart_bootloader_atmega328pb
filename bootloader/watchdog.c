#include "watchdog.h"

#include <avr/wdt.h>

void watchdog_init_bootloader(void)
{
    wdt_disable();
    MCUSR &= ~(1 << WDRF);
    wdt_enable(WDTO_8S);
}

void watchdog_kick(void)
{
    wdt_reset();
}

void watchdog_force_reset(void)
{
    wdt_disable();
    wdt_enable(WDTO_15MS);
    while (1) {
        ;
    }
}
