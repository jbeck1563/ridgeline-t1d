/* The battery log's flash area and its serial commands (README "Battery log"). */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#include "battlog.h"

void battflash_init(void);
/* One battery reading a minute, on the ride loop: writes every BATT_LOG_EVERY-th, the first after
 * boot, and any where USB was plugged or unplugged. pump_s 0 = unknown, pct -1 = none. */
void battflash_sample(int mv, int pct, bool link, uint32_t pump_s);
/* A record right now, before a stop. It is in flash when this returns. */
void battflash_event(enum battlog_event ev, int mv, int pct, bool link, uint32_t pump_s);
/* Reads the serial commands and prints a running dump in slices; call on every ride loop pass.
 * True while a dump runs: call again within 100 ms, or a full log takes minutes. */
bool battflash_poll(void);
