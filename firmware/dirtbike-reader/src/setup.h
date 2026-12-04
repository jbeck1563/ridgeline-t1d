/* Setup mode (report 7.6): WPA2 soft AP and one captive page. Never runs with BLE. */
#pragma once

/* Never returns: ends in a restart (code entered, units changed, pump forgotten, timeout)
 * or, with nothing paired, in deep sleep until the button is pressed. */
void setup_run(void);
