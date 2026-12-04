/* Battery monitor, low-battery shutdown and power management (report 5.3, 7.4). */
#pragma once
#include <stdbool.h>

void power_init(void);
/* Battery voltage in mV, averaged over 16 samples; -1 if the ADC failed. */
int power_vbat_mv(void);
/* Riding mode: 80 MHz max, automatic light sleep between BLE events. */
void power_riding(void);
/* Hold full CPU speed and no light sleep (JPAKE handshake). */
void power_boost(bool on);
/* Deep sleep until the timer (seconds, 0 = none) or the button. Never returns. */
void power_deep_sleep(int seconds);
/* User off: the OFF screen (why: third line or NULL), wait for the button to be let go, then
 * deep sleep until it is pressed. The caller ends the BLE link first. Never returns. */
void power_off(const char *why);
