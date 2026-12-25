/* Reconnect backoff and attempt rate limits (report 7.3, 10 #13). */
#pragma once
#include <stdbool.h>
#include <stdint.h>

/* 0.5 s, 1, 2, 4, 8 s, then every 10 s forever. attempt counts from 0. */
uint32_t backoff_ms(int attempt);

/* Second watchdog (report 7.3): the pump is in range but the link never comes up. Reinit BLE after
 * STACK_RESET_MS, restart after RESTART_MS, both counted only while the pump is being heard: coming
 * back from PUMP_GONE_MS or more out of range starts them again, so that the first advert connects. */
#define PUMP_GONE_MS 60000
#define STACK_RESET_MS (10 * 60000)
#define RESTART_MS (30 * 60000)
typedef struct { /* all zero at boot; 0 = not set */
    int64_t down_since, heard, silent_since, last_reset;
} linkwd_t;
enum linkwd_act { LW_OK, LW_STACK_RESET, LW_RESTART };
void linkwd_scan(linkwd_t *w, int64_t now_ms);  /* a scan starts */
void linkwd_heard(linkwd_t *w, int64_t now_ms); /* an advert from the pump */
void linkwd_lost(linkwd_t *w, int64_t now_ms);  /* the link, or an attempt at one, ended */
void linkwd_ready(linkwd_t *w);
enum linkwd_act linkwd_check(linkwd_t *w, int64_t now_ms);

/* At most `max` events per `window_ms`. */
#define RATELIM_MAX 8
typedef struct {
    int64_t t[RATELIM_MAX];
    int n;
} ratelim_t;
/* Records the attempt and returns true if it is within the limit; false (not recorded) otherwise. */
bool ratelim_take(ratelim_t *r, int64_t now_ms, int max, int64_t window_ms);
/* Number of events recorded in the last window_ms. */
int ratelim_count(ratelim_t *r, int64_t now_ms, int64_t window_ms);

/* Off (captain's options 1 and 2): a button hold while riding, or no pump link for 3 hours.
 * Moonshot W17: one hold only arms the off (status bar HOLD AGAIN = OFF); a release and a
 * second hold within OFF_CONFIRM_MS turn the reader off, so a crash, a strap or a resting
 * thumb cannot switch it off by itself. */
#define OFF_HOLD_MS 3000
#define OFF_CONFIRM_MS 10000
#define AUTO_OFF_MS (3 * 3600 * 1000LL)

/* Riding-mode button. A press that was already down when tracking started (the press that
 * woke the reader, or a setup-mode hold) counts only after a release. */
typedef struct {
    int64_t since;
    bool armed, down, fired;
} button_t;
enum button_ev { BTN_NONE, BTN_PRESS, BTN_HOLD };
/* down: the button now; returns BTN_PRESS on the press edge and BTN_HOLD once, hold_ms later. */
enum button_ev button_update(button_t *b, bool down, int64_t now_ms, int64_t hold_ms);

/* No pump link since link_down_since_ms (boot, or the last link drop) for AUTO_OFF_MS. */
bool auto_off_due(bool link_up, int64_t link_down_since_ms, int64_t now_ms);

/* Off confirmation: feed every button event; true once a second hold lands while armed. */
typedef struct {
    int64_t armed_until; /* 0: not armed */
} offreq_t;
bool off_confirm(offreq_t *o, enum button_ev ev, int64_t now_ms);
bool off_armed(const offreq_t *o, int64_t now_ms);

/* Low battery (report 7.4, moonshot W5/G3). One reading a minute, taken while the display is
 * idle. The stop needs LOWBATT_SAMPLES consecutive readings under the stop threshold, so one
 * sample in a refresh or radio burst cannot end the ride. Cold cells sag under load and
 * recover: with the estimated air temperature below BATT_COLD_C the stop threshold drops by
 * VBAT_COLD_ALLOW_MV, still far above a protection circuit's cut-off (about 2.75-3.0 V).
 * Thresholds are starting points: calibrate them on the bench (README). */
#define VBAT_LOW_MV 3450
#define VBAT_RESUME_MV 3600
#define VBAT_COLD_ALLOW_MV 100
#define BATT_COLD_C 0
#define LOWBATT_SAMPLES 3
typedef struct {
    int below;  /* consecutive readings under the stop threshold */
    int avg_mv; /* moving average for the LOW BATT warning, 0 until the first reading */
} batt_t;
enum batt_state { BATT_OK, BATT_WARN, BATT_STOP };
/* mv <= 0 (ADC failure) changes nothing. */
enum batt_state batt_update(batt_t *b, int mv, int air_c);

/* Hold-up power (moonshot G9, hardware/holdup/README.md): the battery side reads absent for
 * HOLDUP_LOST_SAMPLES consecutive 100 ms polls. Shorter drops are ridden through on the
 * supercap, which is the point of fitting it. */
#define HOLDUP_LOST_SAMPLES 5
typedef struct {
    int lost;
} holdup_t;
bool holdup_update(holdup_t *h, bool battery_present);

/* Rev B charge window (hardware/rev-b/README.md). The BQ25185's own TS window is about 1 to 60 C
 * with no JEITA steps; while the reader is awake the firmware narrows it to CHARGE_MIN_C..
 * CHARGE_MAX_C by disabling the charger (/CE high), with CHARGE_HYST_C of hysteresis at both ends.
 * ntc_temp_c: the TS pin voltage (38 uA from the charger into a 10k, beta 3380 NTC) to deg C;
 * false when the pin is unbiased (no adapter: the current source is off) or out of range. */
#define CHARGE_MIN_C 5
#define CHARGE_MAX_C 45
#define CHARGE_HYST_C 3
bool ntc_temp_c(int ts_mv, int *temp_c);
bool charge_allowed(bool was_allowed, int temp_c);

/* Stored-secret rejections (moonshot W9). A rejected login keeps the secret and retries every
 * SECRET_RETRY_MS (PAIR AGAIN shows meanwhile); the secret is erased only after
 * SECRET_REJECTS_MAX rejections on separate connections with no successful login between. */
#define SECRET_REJECTS_MAX 3
#define SECRET_RETRY_MS (5 * 60000)
bool secret_should_erase(int rejects);

/* Rough charge left from a resting voltage, for the setup page (G3). A typical LiPo curve,
 * 0 % at the stop threshold; it reads low under load (Wi-Fi on) and in the cold. */
int batt_percent(int mv);
