/* Board pins (Heltec Vision Master E290, or Rev B in board_revb.h) and the reader's tunables
 * (report sections 5, 7, 8). */
#pragma once

#include "policy.h" /* battery thresholds and the other host-tested tunables */

#ifdef BOARD_REVB
#include "board_revb.h"
#else /* Heltec Vision Master E290 */
/* E-paper (SSD1680, DEPG0290BNS800F6) */
#ifdef SIM /* Velxio's panel model only receives SPI on the S3's default FSPI pins */
#define PIN_EPD_MOSI 11
#define PIN_EPD_CLK 12
#define PIN_EPD_CS 10
#else
#define PIN_EPD_MOSI 1
#define PIN_EPD_CLK 2
#define PIN_EPD_CS 3
#endif
#define PIN_EPD_DC 4
#define PIN_EPD_RST 5
#define PIN_EPD_BUSY 6
#define PIN_VEXT 18 /* peripheral power, active high */

/* User button (active low) and battery divider */
#define PIN_BUTTON 21
#define PIN_VBAT_ADC 7  /* ADC1 channel 6 */
#define PIN_ADC_CTRL 46 /* high = divider enabled */
/* Divider R13 390k / R15 100k (schematic V0.3.1): nominal 4.9. Calibrate on the setup page
 * against a meter (moonshot W6); the calibrated value lives in NVS. */
#define VBAT_SCALE_MILLI 4900
#define VBAT_SCALE_MIN_MILLI 4000
#define VBAT_SCALE_MAX_MILLI 6000

/* Hold-up power (moonshot G9, hardware/holdup/README.md): the battery side of the hold-up
 * diode, through a 2N7002, on header P4 pin 35 (GPIO17: free on schematic V0.3.1 and the V1
 * pin map). Low = battery present; high (internal pull-up) = battery gone. Used only when
 * "hold-up fitted" is ticked on the setup page. */
#define PIN_HOLDUP_SENSE 17
#define HOLDUP_DEFAULT 0 /* the add-on hold-up is optional on the E290 */

#endif

/* Low battery (report 7.4, policy.h): shut down after LOWBATT_SAMPLES low minutes, resume only
 * above VBAT_RESUME_MV. */
#define LOWBATT_RECHECK_S 600

/* Battery log (battflash.c): a record every 2nd battery reading, so every 2 minutes. 32 sectors
 * (128 KB) hold at least 6,324 records, 8.7 days; each sector is erased once per that time. */
#define BATT_LOG_EVERY 2
#define BATT_LOG_SECTORS 32

/* E-paper temperature policy (report 8.4). The only sensor is the ESP32-S3 die, which runs
 * warmer than the air in the case (moonshot W10). DIE_TO_AIR_OFFSET_C is subtracted from the
 * die reading to estimate the air; bench-calibrate it: a thermometer in the closed case next
 * to the board, compare with the logged "die" value after 30 min of riding mode, at room
 * temperature and in a fridge. The thresholds below are on the air estimate. */
#define DIE_TO_AIR_OFFSET_C 5
#define COLD_FULL_ONLY_C 10
#define COLD_WARN_C 0

/* Supervisor (report 7.3) */
#define CONNECT_TIMEOUT_MS 10000
#define STEP_TIMEOUT_MS 5000
#define SYNC_TIMEOUT_MS 15000 /* BLE host start or reset to controller sync */
#define STACK_RESET_MS (10 * 60000) /* not READY for 10 min while the pump is seen: reinit BLE */
#define RESTART_MS (30 * 60000)     /* not READY for 30 min: restart */
#define OTHER_APP_BACKOFF_MS 60000
#define PAIR_ATTEMPTS_MAX 3          /* code pairings per window (report 10 #13) */
#define PAIR_WINDOW_MS (10 * 60000)
#define AUTH_FAIL_PROBLEM 5          /* consecutive auth failures with the secret: PAIRING PROBLEM */

/* Setup mode (report 7.6) */
#define SETUP_TIMEOUT_MS (10 * 60000)
#define BUTTON_HOLD_MS 1000
