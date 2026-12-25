/* Everything the reader keeps (report 7.4): the pairing blob, the setup page's settings, the
 * reset ring, the last ride summary and the ride upload queue in NVS; the setup page's code
 * handoff, uptime, the ride graph, the power samples and the running ride summary in RTC
 * memory. Nothing here is written to flash while riding except once after a pairing (the battery
 * log is battflash.c); the ride summary and its upload record are written once when the reader stops. */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#include "ridelog.h"
#include "stats.h"
#include "view.h"

#define PAIRING_VERSION 1
typedef struct {
    uint8_t version;
    uint8_t addr_type;
    uint8_t addr[6];
    uint8_t secret[32];
    uint16_t api_major, api_minor;
    uint32_t serial;
    uint32_t crc; /* CRC32 of everything above */
} pairing_t;

typedef struct {
    uint8_t reason; /* esp_reset_reason_t */
    uint32_t uptime_s; /* of the run that ended, 0 if unknown */
} reset_entry_t;
#define RESET_RING 16

void store_init(void);
bool store_load_pairing(pairing_t *p);
bool store_save_pairing(pairing_t *p); /* fills version and crc */
void store_forget(bool bonds_too);     /* the pairing blob, and optionally every BLE bond */
bool store_mmol(void);
void store_set_mmol(bool mmol);
int store_low_mgdl(void);            /* LOW GLUCOSE threshold, LOW_DEFAULT_MGDL if unset */
void store_set_low_mgdl(int mgdl);   /* clamped to LOW_MIN_MGDL..LOW_MAX_MGDL */
int store_vbat_scale_milli(void);    /* battery divider scale x1000, VBAT_SCALE_MILLI if unset */
void store_set_vbat_scale_milli(int s);
bool store_holdup(void);             /* hold-up supercap fitted (G9) */
void store_set_holdup(bool on);
void store_save_ride(void);          /* the RTC ride summary to NVS, once per ride, and the ride
                                        record to the upload queue (G18) */
bool store_last_ride(ride_stats_t *out);
void store_log_reset(uint8_t reason);
int store_resets(reset_entry_t out[RESET_RING]); /* newest first; returns count */

/* Ride upload queue (G18): the newest RIDE_QUEUE rides not yet confirmed by Ridgeline (a full
 * queue drops its oldest). A record leaves only through store_queue_drop, after the server
 * confirmed it. */
#define RIDE_QUEUE 8
int store_queue_count(void);
bool store_queue_oldest(ride_rec_t *out, int *slot);
void store_queue_drop(int slot);

/* Upload settings from the setup page: home Wi-Fi and the Ridgeline endpoint. ssid "" = off. */
typedef struct {
    char ssid[33], pass[65], url[129], token[129];
} upload_cfg_t;
bool store_upload_cfg(upload_cfg_t *c); /* false (and c zeroed) when upload is off */
void store_set_upload_cfg(const upload_cfg_t *c);

/* RTC handoff from the setup page to the next (riding) boot. */
void rtc_set_code(const char code[6]);
bool rtc_take_code(char out[7]); /* erases it */
void rtc_set_uptime(uint32_t s);
bool rtc_lowbatt(void);
void rtc_set_lowbatt(bool on);

/* Ride graph mirror and running ride summary (moonshot G5, G7), in RTC memory: they survive
 * watchdog, panic and brown-out resets. new_ride (power-on, wake from deep sleep) starts both
 * afresh; otherwise a valid copy carries on and the reset is counted. */
void rtc_ride_begin(bool new_ride);
ride_t *rtc_ride(void);
ride_stats_t *rtc_stats(void);
power_log_t *rtc_power(void);
void rtc_ride_commit(void); /* after changing either: refreshes the checksums */
