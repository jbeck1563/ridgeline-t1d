/* Battery monitor, low-battery shutdown and power management (report 5.3, 7.4). */
#pragma once
#include <stdbool.h>

void power_init(void);
/* Battery voltage in mV, averaged over 16 samples, times the calibrated scale; -1 if the ADC failed. */
int power_vbat_mv(void);
/* The divider's output at the ADC pin in mV (setup page calibration), -1 if the ADC failed. */
int power_vbat_pin_mv(void);
int power_vbat_scale_milli(void);
void power_set_vbat_scale_milli(int s); /* after a setup-page calibration (also saved in NVS) */
/* Hold-up sense (G9): the battery side of the hold-up diode is powered. Meaningless unless the
 * hold-up is fitted (store_holdup()). */
bool power_battery_present(void);
/* Riding mode: 40 MHz idle, 240 MHz busy, BLE modem sleep; automatic light sleep only in a
 * LIGHT_SLEEP build. Call after the button pin is configured. */
void power_riding(void);
/* Hold full CPU speed and no light sleep (JPAKE handshake). */
void power_boost(bool on);
/* Deep sleep until the timer (seconds, 0 = none) or the button. Never returns. */
void power_deep_sleep(int seconds);
/* User off: the OFF screen (why: third line or NULL), wait for the button to be let go, then
 * deep sleep until it is pressed. The caller ends the BLE link first. Never returns. */
void power_off(const char *why);
/* After a hold-up power-loss screen: deep sleep until the battery side comes back (GPIO17 low)
 * or the button. Never returns. */
void power_power_lost(void);
