/* Heltec Vision Master E290 pins and the reader's tunables (report sections 5, 7, 8). */
#pragma once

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
#define VBAT_SCALE 4.9f /* 390k/100k; calibrate against a meter on the bench */

/* Low battery (report 7.4): shut down below LOW, resume only above LOW + hysteresis. */
#define VBAT_LOW_MV 3450
#define VBAT_RESUME_MV 3600
#define LOWBATT_RECHECK_S 600

/* E-paper temperature policy (report 8.4), from the ESP32-S3's own sensor. */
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
