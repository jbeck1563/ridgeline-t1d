/* Everything the reader keeps (report 7.4): the pairing blob, units and the reset ring in
 * NVS; the setup page's code handoff and uptime in RTC memory. Nothing is written while riding
 * except once after a pairing. */
#pragma once
#include <stdbool.h>
#include <stdint.h>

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
void store_log_reset(uint8_t reason);
int store_resets(reset_entry_t out[RESET_RING]); /* newest first; returns count */

/* RTC handoff from the setup page to the next (riding) boot. */
void rtc_set_code(const char code[6]);
bool rtc_take_code(char out[7]); /* erases it */
void rtc_set_uptime(uint32_t s);
bool rtc_lowbatt(void);
void rtc_set_lowbatt(bool on);
