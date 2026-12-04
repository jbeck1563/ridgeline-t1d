/* Small SSD1680 driver for the DEPG0290BNS800F6 panel (report 8.3). The panel is powered
 * (VEXT) only during a refresh; both RAMs are rewritten every time, so nothing depends on
 * the controller keeping state across power-off. */
#pragma once
#include <stdbool.h>

#include "render.h"

void epd_init(void);
/* full: temperature-compensated OTP waveform (0xF7). Otherwise a partial update from `prev`.
 * Returns false on a BUSY timeout (display fault); the panel is powered down either way. */
bool epd_show(const fb_t *fb, const fb_t *prev, bool full);
