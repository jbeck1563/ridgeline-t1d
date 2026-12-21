/* Dirt bike reader Rev B board (hardware/rev-b): ESP32-S3-MINI-1-N8 (8 MB flash, no PSRAM).
 * Included by board.h when BOARD_REVB is defined (env revb in platformio.ini). Pin map: the
 * schematic's net labels, hardware/rev-b/gen/design.py. */
#pragma once

/* E-paper (GDEY029T94, SSD1680) on the S3's native FSPI pins. PIN_VEXT is the TPS22917 load
 * switch ON pin (active high, 100k pull-down): the panel and its boost are powered only during
 * a refresh, and every panel line is driven low while it is off (epd.c), so nothing back-powers
 * the panel through its input clamps. */
#define PIN_EPD_MOSI 11
#define PIN_EPD_CLK 12
#define PIN_EPD_CS 10
#define PIN_EPD_DC 9
#define PIN_EPD_RST 8
#define PIN_EPD_BUSY 7
#define PIN_VEXT 13

#define PIN_BUTTON 21 /* active low, 10k pull-up R2 and the internal pull-up */

/* MAX17048 fuel gauge (I2C 0x36, 4.7k pull-ups) on the battery: power_vbat_pin_mv() is its cell
 * voltage, so the setup page's calibration scale is a small trim around 1.000. */
#define PIN_I2C_SDA 18
#define PIN_I2C_SCL 47
#define PIN_FG_ALRT 16 /* open drain, 100k pull-up: unused by this firmware */
#define VBAT_SCALE_MILLI 1000
#define VBAT_SCALE_MIN_MILLI 950
#define VBAT_SCALE_MAX_MILLI 1050

/* BQ25185 charger: STAT1/STAT2 open drain with 100k pull-ups, /CE with a 100k pull-down
 * (charging on unless the firmware drives it high), TS through 100k + 10 nF to an ADC pin. */
#define PIN_CHG_STAT1 4
#define PIN_CHG_STAT2 5
#define PIN_CHG_CE 6
#define PIN_TS_ADC 1    /* ADC1 channel 0 */
#define PIN_VBUS_SENSE 2 /* ADC1 channel 1: VBUS through 100k / 100k (5 V -> 2.5 V) */
#define VBUS_DIV_NUM 200
#define VBUS_DIV_DEN 100
#define VBUS_PRESENT_MV 4000

/* TPL5010 hardware watchdog: 7.1 min interval (R20 49.9k). DONE after each completed refresh;
 * RSTn reaches EN only while WDT_ARM is high (riding mode). */
#define PIN_WDT_DONE 14
#define PIN_WDT_ARM 15

/* Hold-up (hardware/rev-b/README.md): VSYS through a 2N7002, low = battery side present. Fitted
 * on every Rev B board. */
#define PIN_HOLDUP_SENSE 17
#define HOLDUP_DEFAULT 1
