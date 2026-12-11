#include "store.h"

#include <stddef.h>
#include <string.h>

#include "board.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "esp_rom_crc.h"
#include "nvs.h"
#include "nvs_flash.h"

static const char *TAG = "store";
#define NS "reader"
#define RTC_MAGIC 0x52445231u

static RTC_NOINIT_ATTR struct {
    uint32_t magic;
    char code[6];
    uint8_t has_code, lowbatt;
    uint32_t uptime_s;
} rtc;

void store_init(void)
{
    esp_err_t e = nvs_flash_init();
    if (e == ESP_ERR_NVS_NO_FREE_PAGES || e == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_LOGW(TAG, "NVS reformatted (%s)", esp_err_to_name(e));
        nvs_flash_erase();
        e = nvs_flash_init();
    }
    ESP_ERROR_CHECK(e);
    if (rtc.magic != RTC_MAGIC) { /* power-on: RTC memory holds garbage */
        memset(&rtc, 0, sizeof rtc);
        rtc.magic = RTC_MAGIC;
    }
}

static uint32_t pairing_crc(const pairing_t *p) { return esp_rom_crc32_le(0, (const uint8_t *)p, offsetof(pairing_t, crc)); }

bool store_load_pairing(pairing_t *p)
{
    nvs_handle_t h;
    size_t len = sizeof *p;
    bool ok = false;
    if (nvs_open(NS, NVS_READONLY, &h) == ESP_OK) {
        ok = nvs_get_blob(h, "pair", p, &len) == ESP_OK && len == sizeof *p && p->version == PAIRING_VERSION &&
             p->crc == pairing_crc(p);
        nvs_close(h);
    }
    if (!ok)
        memset(p, 0, sizeof *p);
    return ok;
}

bool store_save_pairing(pairing_t *p)
{
    nvs_handle_t h;
    p->version = PAIRING_VERSION;
    p->crc = pairing_crc(p);
    if (nvs_open(NS, NVS_READWRITE, &h) != ESP_OK)
        return false;
    bool ok = nvs_set_blob(h, "pair", p, sizeof *p) == ESP_OK && nvs_commit(h) == ESP_OK;
    nvs_close(h);
    ESP_LOGI(TAG, "pairing saved: %d", ok);
    return ok;
}

void store_forget(bool bonds_too)
{
    nvs_handle_t h;
    if (nvs_open(NS, NVS_READWRITE, &h) == ESP_OK) {
        nvs_erase_key(h, "pair");
        nvs_commit(h);
        nvs_close(h);
    }
    if (bonds_too && nvs_open("nimble_bond", NVS_READWRITE, &h) == ESP_OK) { /* NimBLE's bond store namespace */
        nvs_erase_all(h);
        nvs_commit(h);
        nvs_close(h);
    }
    ESP_LOGW(TAG, "pairing erased%s", bonds_too ? ", bonds erased" : "");
}

static int get_u16(const char *key, int dflt)
{
    nvs_handle_t h;
    uint16_t v;
    int out = dflt;
    if (nvs_open(NS, NVS_READONLY, &h) == ESP_OK) {
        if (nvs_get_u16(h, key, &v) == ESP_OK)
            out = v;
        nvs_close(h);
    }
    return out;
}

static void set_u16(const char *key, int v)
{
    nvs_handle_t h;
    if (nvs_open(NS, NVS_READWRITE, &h) == ESP_OK) {
        nvs_set_u16(h, key, (uint16_t)v);
        nvs_commit(h);
        nvs_close(h);
    }
}

int store_low_mgdl(void)
{
    int v = get_u16("low", LOW_DEFAULT_MGDL);
    return v < LOW_MIN_MGDL || v > LOW_MAX_MGDL ? LOW_DEFAULT_MGDL : v;
}

void store_set_low_mgdl(int v)
{
    set_u16("low", v < LOW_MIN_MGDL ? LOW_MIN_MGDL : v > LOW_MAX_MGDL ? LOW_MAX_MGDL : v);
}

int store_vbat_scale_milli(void)
{
    int v = get_u16("vscale", VBAT_SCALE_MILLI);
    return v < VBAT_SCALE_MIN_MILLI || v > VBAT_SCALE_MAX_MILLI ? VBAT_SCALE_MILLI : v;
}

void store_set_vbat_scale_milli(int v) { set_u16("vscale", v); }

bool store_holdup(void) { return get_u16("holdup", 0) != 0; }
void store_set_holdup(bool on) { set_u16("holdup", on); }

bool store_mmol(void)
{
    nvs_handle_t h;
    uint8_t v = 1; /* default mmol/L, as the Ridgeline report */
    if (nvs_open(NS, NVS_READONLY, &h) == ESP_OK) {
        nvs_get_u8(h, "mmol", &v);
        nvs_close(h);
    }
    return v != 0;
}

void store_set_mmol(bool mmol)
{
    nvs_handle_t h;
    if (nvs_open(NS, NVS_READWRITE, &h) == ESP_OK) {
        nvs_set_u8(h, "mmol", mmol);
        nvs_commit(h);
        nvs_close(h);
    }
}

void store_log_reset(uint8_t reason)
{
    reset_entry_t ring[RESET_RING] = {0};
    nvs_handle_t h;
    if (nvs_open(NS, NVS_READWRITE, &h) != ESP_OK)
        return;
    size_t len = sizeof ring;
    if (nvs_get_blob(h, "resets", ring, &len) != ESP_OK || len != sizeof ring)
        memset(ring, 0, sizeof ring);
    memmove(&ring[1], &ring[0], sizeof ring - sizeof ring[0]);
    ring[0] = (reset_entry_t){reason, rtc.uptime_s};
    rtc.uptime_s = 0;
    nvs_set_blob(h, "resets", ring, sizeof ring);
    nvs_commit(h);
    nvs_close(h);
}

int store_resets(reset_entry_t out[RESET_RING])
{
    nvs_handle_t h;
    size_t len = sizeof(reset_entry_t) * RESET_RING;
    int n = 0;
    if (nvs_open(NS, NVS_READONLY, &h) == ESP_OK) {
        if (nvs_get_blob(h, "resets", out, &len) == ESP_OK)
            for (n = 0; n < RESET_RING && out[n].reason; n++)
                ;
        nvs_close(h);
    }
    return n;
}

void rtc_set_code(const char code[6])
{
    memcpy(rtc.code, code, 6);
    rtc.has_code = 1;
}

bool rtc_take_code(char out[7])
{
    if (!rtc.has_code)
        return false;
    memcpy(out, rtc.code, 6);
    out[6] = 0;
    memset(rtc.code, 0, sizeof rtc.code);
    rtc.has_code = 0;
    for (int i = 0; i < 6; i++)
        if (out[i] < '0' || out[i] > '9')
            return false;
    return true;
}

void rtc_set_uptime(uint32_t s) { rtc.uptime_s = s; }
bool rtc_lowbatt(void) { return rtc.lowbatt; }
void rtc_set_lowbatt(bool on) { rtc.lowbatt = on; }

/* ---- ride graph mirror and ride summary in RTC memory ---- */
static RTC_NOINIT_ATTR struct {
    uint32_t magic;
    ride_t ride;
    ride_stats_t stats;
    uint8_t saved; /* the summary is in NVS already */
    uint32_t crc;
} rr;

static uint32_t rr_crc(void) { return esp_rom_crc32_le(0, (const uint8_t *)&rr, offsetof(typeof(rr), crc)); }

void rtc_ride_begin(bool new_ride)
{
    bool valid = rr.magic == RTC_MAGIC && rr.crc == rr_crc() && rr.stats.version == STATS_VERSION &&
                 rr.ride.count >= 0 && rr.ride.count <= RIDE_MAX && rr.ride.head >= 0 && rr.ride.head < RIDE_MAX;
    if (valid && !new_ride) {
        if (rr.stats.ride_ms && rr.stats.resets < 255) /* not the restart that closes setup */
            rr.stats.resets++;
        ESP_LOGW(TAG, "ride carries on after a reset: %d graph points", rr.ride.count);
    } else {
        if (valid && !rr.saved && rr.stats.ride_ms) /* ended without a save (power loss, crash) */
            store_save_ride();
        memset(&rr, 0, sizeof rr);
        rr.magic = RTC_MAGIC;
        stats_start(&rr.stats);
    }
    rr.saved = 0;
    rtc_ride_commit();
}

ride_t *rtc_ride(void) { return &rr.ride; }
ride_stats_t *rtc_stats(void) { return &rr.stats; }
void rtc_ride_commit(void) { rr.crc = rr_crc(); }

void store_save_ride(void)
{
    nvs_handle_t h;
    if (nvs_open(NS, NVS_READWRITE, &h) != ESP_OK)
        return;
    bool ok = nvs_set_blob(h, "ride", &rr.stats, sizeof rr.stats) == ESP_OK && nvs_commit(h) == ESP_OK;
    nvs_close(h);
    if (ok) {
        rr.saved = 1;
        rtc_ride_commit();
    }
    char line[240];
    stats_format(&rr.stats, line, sizeof line);
    ESP_LOGI(TAG, "ride saved (%d): %s", ok, line);
}

bool store_last_ride(ride_stats_t *out)
{
    nvs_handle_t h;
    size_t len = sizeof *out;
    bool ok = false;
    if (nvs_open(NS, NVS_READONLY, &h) == ESP_OK) {
        ok = nvs_get_blob(h, "ride", out, &len) == ESP_OK && len == sizeof *out && out->version == STATS_VERSION;
        nvs_close(h);
    }
    return ok;
}
