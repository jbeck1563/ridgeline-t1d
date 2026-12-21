/* MAX17048 fuel gauge (Rev B only). */
#pragma once
#include <stdbool.h>

bool fg_init(void);
/* Cell voltage in mV, -1 if the gauge did not answer. */
int fg_vcell_mv(void);
/* ModelGauge state of charge in whole percent, -1 if the gauge did not answer. */
int fg_soc_pct(void);
