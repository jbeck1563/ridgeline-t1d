/* Reconnect backoff and attempt rate limits (report 7.3, 10 #13). */
#pragma once
#include <stdbool.h>
#include <stdint.h>

/* 0.5 s, 1, 2, 4, 8 s, then every 10 s forever. attempt counts from 0. */
uint32_t backoff_ms(int attempt);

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

/* Off (captain's options 1 and 2): a button hold while riding, or no pump link for 3 hours. */
#define OFF_HOLD_MS 3000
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
