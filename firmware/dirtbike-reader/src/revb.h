/* Rev B board support: BQ25185 charger status and charge window, USB (VBUS) sense, TPL5010
 * hardware watchdog (hardware/rev-b/README.md). Only built with BOARD_REVB. */
#pragma once
#include <stdbool.h>

enum chg_state { CHG_DONE_OR_OFF, CHG_CHARGING, CHG_FAULT, CHG_LATCHED };
extern const char *const CHG_NAME[];

void revb_init(void);
bool revb_usb_present(void);
enum chg_state revb_charger(void);
/* Once a minute while awake: read the NTC and keep the charger inside CHARGE_MIN_C..CHARGE_MAX_C
 * (policy.h). Logs the state; the setup page shows it too. */
void revb_charge_poll(void);
/* The charger state line for the log and the setup page. */
void revb_charge_text(char *buf, int len);

/* Hardware watchdog: arm (riding mode), disarm (before deep sleep), feed (after each completed
 * refresh). Arming feeds first: a WAKE left unanswered while disarmed would otherwise reset the
 * reader at the next interval. */
void revb_wdt_arm(bool on);
void revb_wdt_feed(void);
