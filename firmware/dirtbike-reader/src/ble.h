/* Riding mode: NimBLE central and the link supervisor (report 2.3, 2.7, 7.3). */
#pragma once

#include "store.h"

/* pairing: valid stored pairing or NULL; code: 6 digits from the setup page or NULL.
 * Never returns: low battery and restarts leave through a controlled stop. */
void ride_run(const pairing_t *pairing, const char *code);
