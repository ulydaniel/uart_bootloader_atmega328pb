#include "watchdog.h"            /* Prototypes for the three watchdog helpers below */

#include <avr/wdt.h>             /* wdt_enable / disable / reset macros from avr-libc */

/* Prepare watchdog for bootloader use: clear reset flag and arm a long timeout. */
void watchdog_init_bootloader(void)
{
    wdt_disable();               /* Start from a known-off state (safe after reset) */
    MCUSR &= ~(1 << WDRF);       /* Clear Watchdog Reset Flag in MCU status register */
    wdt_enable(WDTO_8S);         /* Enable WDT with ~8 s timeout — covers flash SPM waits */
}

/* Pet the watchdog so the MCU does not reset during long idle / flash operations. */
void watchdog_kick(void)
{
    wdt_reset();                 /* Hardware reset of the WDT countdown timer */
}

/* Force a MCU reset by enabling the shortest watchdog timeout and spinning forever. */
void watchdog_force_reset(void)
{
    wdt_disable();               /* Briefly disable before changing timeout (avr-libc pattern) */
    wdt_enable(WDTO_15MS);       /* Arm ~15 ms timeout — next tick will reset the chip */
    while (1) {                  /* Wait here until the watchdog fires a system reset */
        ;
    }
}
