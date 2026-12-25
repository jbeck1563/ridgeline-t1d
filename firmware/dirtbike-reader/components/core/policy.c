#include "policy.h"

#include <math.h>
#include <stddef.h>

uint32_t backoff_ms(int attempt)
{
    static const uint32_t steps[] = {500, 1000, 2000, 4000, 8000};
    return attempt < 0 ? 500 : attempt < 5 ? steps[attempt] : 10000;
}

void linkwd_scan(linkwd_t *w, int64_t now)
{
    if (!w->silent_since) /* a rescan with nothing heard is the same silence */
        w->silent_since = now;
}

void linkwd_heard(linkwd_t *w, int64_t now)
{
    if (w->silent_since && now - w->silent_since >= PUMP_GONE_MS)
        w->down_since = now;
    w->silent_since = 0;
    w->heard = now;
}

void linkwd_lost(linkwd_t *w, int64_t now)
{
    if (!w->down_since)
        w->down_since = now;
}

void linkwd_ready(linkwd_t *w) { w->down_since = 0; }

enum linkwd_act linkwd_check(linkwd_t *w, int64_t now)
{
    if (!w->down_since || !w->heard || now - w->heard >= PUMP_GONE_MS)
        return LW_OK;
    int64_t down = now - w->down_since;
    if (down > RESTART_MS)
        return LW_RESTART;
    if (down > STACK_RESET_MS && now - w->last_reset > STACK_RESET_MS) {
        w->last_reset = now;
        return LW_STACK_RESET;
    }
    return LW_OK;
}

static void expire(ratelim_t *r, int64_t now, int64_t window)
{
    int k = 0;
    for (int i = 0; i < r->n; i++)
        if (now - r->t[i] < window)
            r->t[k++] = r->t[i];
    r->n = k;
}

int ratelim_count(ratelim_t *r, int64_t now, int64_t window)
{
    expire(r, now, window);
    return r->n;
}

bool ratelim_take(ratelim_t *r, int64_t now, int max, int64_t window)
{
    expire(r, now, window);
    if (r->n >= max || r->n >= RATELIM_MAX)
        return false;
    r->t[r->n++] = now;
    return true;
}

enum button_ev button_update(button_t *b, bool down, int64_t now, int64_t hold_ms)
{
    if (!down) {
        b->armed = true;
        b->down = b->fired = false;
        return BTN_NONE;
    }
    if (!b->armed)
        return BTN_NONE;
    if (!b->down) {
        b->down = true;
        b->since = now;
        return BTN_PRESS;
    }
    if (!b->fired && now - b->since >= hold_ms) {
        b->fired = true;
        return BTN_HOLD;
    }
    return BTN_NONE;
}

bool auto_off_due(bool link_up, int64_t link_down_since, int64_t now)
{
    return !link_up && now - link_down_since >= AUTO_OFF_MS;
}

bool off_armed(const offreq_t *o, int64_t now) { return o->armed_until && now < o->armed_until; }

bool off_confirm(offreq_t *o, enum button_ev ev, int64_t now)
{
    if (o->armed_until && now >= o->armed_until)
        o->armed_until = 0;
    if (ev != BTN_HOLD)
        return false;
    if (o->armed_until) /* button_update gives one hold per press: this one followed a release */
        return true;
    o->armed_until = now + OFF_CONFIRM_MS;
    return false;
}

enum batt_state batt_update(batt_t *b, int mv, int air_c)
{
    if (mv > 0) {
        int stop = VBAT_LOW_MV - (air_c < BATT_COLD_C ? VBAT_COLD_ALLOW_MV : 0);
        b->below = mv < stop ? b->below + 1 : 0;
        b->avg_mv = b->avg_mv ? (2 * b->avg_mv + mv) / 3 : mv;
    }
    if (b->below >= LOWBATT_SAMPLES)
        return BATT_STOP;
    return b->avg_mv && b->avg_mv < VBAT_RESUME_MV ? BATT_WARN : BATT_OK;
}

bool holdup_update(holdup_t *h, bool present)
{
    h->lost = present ? 0 : h->lost + 1;
    return h->lost >= HOLDUP_LOST_SAMPLES;
}

bool ntc_temp_c(int ts_mv, int *temp_c)
{
    /* Below 60 mV is unbiased or hotter than 70 C; above 1500 mV is colder than -10 C (or open). */
    if (ts_mv < 60 || ts_mv > 1500)
        return false;
    float r = ts_mv * 1000.0f / 38.0f; /* ohms: mV / 38 uA */
    float t = 1.0f / (1.0f / 298.15f + logf(r / 10000.0f) / 3380.0f) - 273.15f;
    *temp_c = (int)lroundf(t);
    return true;
}

bool charge_allowed(bool was_allowed, int temp_c)
{
    if (was_allowed)
        return temp_c >= CHARGE_MIN_C && temp_c <= CHARGE_MAX_C;
    return temp_c >= CHARGE_MIN_C + CHARGE_HYST_C && temp_c <= CHARGE_MAX_C - CHARGE_HYST_C;
}

bool secret_should_erase(int rejects) { return rejects >= SECRET_REJECTS_MAX; }

int batt_percent(int mv)
{
    static const int T[][2] = {{4200, 100}, {4100, 90}, {4000, 78}, {3900, 64}, {3800, 48},
                               {3750, 38}, {3700, 28}, {3650, 18}, {3600, 10}, {3500, 4}, {VBAT_LOW_MV, 0}};
    if (mv >= T[0][0])
        return 100;
    for (size_t i = 1; i < sizeof T / sizeof T[0]; i++)
        if (mv >= T[i][0])
            return T[i][1] + (mv - T[i][0]) * (T[i - 1][1] - T[i][1]) / (T[i - 1][0] - T[i][0]);
    return 0;
}
