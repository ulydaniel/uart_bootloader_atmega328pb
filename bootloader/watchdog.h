#ifndef WATCHDOG_H
#define WATCHDOG_H

#include <stdint.h>

void watchdog_init_bootloader(void);
void watchdog_kick(void);
void watchdog_force_reset(void);

#endif
