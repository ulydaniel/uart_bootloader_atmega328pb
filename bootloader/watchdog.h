#ifndef WATCHDOG_H               /* Include guard start */
#define WATCHDOG_H               /* Mark header as included */

#include <stdint.h>              /* Kept for consistency with other module headers */

void watchdog_init_bootloader(void); /* Clear WDRF and enable long WDT timeout */
void watchdog_kick(void);        /* Reset (pet) the watchdog timer */
void watchdog_force_reset(void); /* Intentionally reset the MCU via short WDT */

#endif                           /* Include guard end */
