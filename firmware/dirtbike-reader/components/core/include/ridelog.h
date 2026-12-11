/* Post-ride log (moonshot G18): what a finished ride leaves for Ridgeline. The firmware keeps
 * the power samples in RTC memory with the ride graph and the summary, freezes all three into
 * one record at the ride's end (NVS, a small queue), and uploads the queue from setup mode only,
 * over the home Wi-Fi. A record is erased only after Ridgeline confirms it; its random id makes
 * a repeated upload a no-op on the server. Portable: the host tests check the JSON. */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "stats.h"
#include "view.h"

#define RIDELOG_VERSION 1
#define POWER_LOG_MAX 48                 /* one sample every 10 min: the last 8 h of a ride */
#define POWER_LOG_EVERY_MS (10 * 60000)
#define RIDELOG_MIN_RIDE_MS 60000        /* shorter runs (bench power cycles) are not queued */

typedef struct {
    uint32_t t;      /* pump clock, seconds since 2008-01-01 (pump local); 0 = unknown */
    uint16_t vbat_mv; /* 0 = no reading */
    int8_t air_c;
    uint8_t pad;
} power_pt_t;

typedef struct {
    power_pt_t pt[POWER_LOG_MAX];
    int head, count;
    uint32_t last_ms; /* ride_ms at the last sample */
} power_log_t;

typedef struct {
    uint8_t version;
    uint8_t id[8];   /* random at freeze: the server's idempotency key */
    ride_stats_t stats;
    ride_t ride;
    power_log_t power;
} ride_rec_t;

/* Riding: one sample per POWER_LOG_EVERY_MS of ride time (the first at once); the newest
 * POWER_LOG_MAX are kept. Returns true when it took one. */
bool power_log_maybe(power_log_t *p, uint32_t ride_ms, uint32_t pump_t, int mv, int air_c);

/* The upload body: {"v":1,"id":"..","device":"..","fw":"..","stats":{..},"glucose":[[t,mgdl]..],
 * "power":[[t,mv,c]..]}, oldest point first. device: 12 hex digits; fw: the app version (only
 * [0-9A-Za-z._+-] are kept). Returns the length, or -1 if it does not fit in cap (out is then
 * an empty string); never writes past cap. */
int ridelog_json(const ride_rec_t *r, const char *device, const char *fw, char *out, size_t cap);
/* Setup page form values (application/x-www-form-urlencoded): '+' and %XX decoded in place.
 * False on a bad escape or any control character (a CR or LF in the token would split the
 * upload's HTTP header). */
bool form_decode(char *s);
/* NULL when the upload settings are usable, else the reason, for the setup page. ssid 1-32
 * bytes; pass empty (open network) or 8-63; url http:// or https:// with a host, no spaces;
 * token 1-128 printable characters. */
const char *upload_cfg_check(const char *ssid, const char *pass, const char *url, const char *token);

/* Enough for any record (host-tested with full buffers and the widest values). */
#define RIDELOG_JSON_MAX 8192
