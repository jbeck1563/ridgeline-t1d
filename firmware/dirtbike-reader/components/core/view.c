#include "view.h"

#include <stdio.h>
#include <string.h>

int64_t pump_now(const pump_data_t *p, int64_t now_ms)
{
    if (!p->have_clock)
        return -1;
    return (int64_t)p->clock_pump + (now_ms - p->clock_mono_ms) / 1000;
}

int trend_from_rate(int8_t r)
{
    if (r <= -3) return 7;
    if (r <= -2) return 6;
    if (r <= -1) return 5;
    if (r < 1) return 4;
    if (r < 2) return 3;
    if (r < 3) return 2;
    return 1;
}

static void hhmm(char *out, uint32_t t) /* pump-local seconds since 2008-01-01 00:00 */
{
    uint32_t d = t % 86400;
    snprintf(out, 6, "%02u:%02u", (unsigned)(d / 3600), (unsigned)(d % 3600 / 60));
}

static void bar(view_t *v, const char *text)
{
    if (!v->bar[0]) { /* first (most important) problem wins */
        snprintf(v->bar, sizeof v->bar, "%.27s", text);
        v->bar_alert = true;
    }
}

void view_compute(const ui_in_t *in, int64_t now_ms, view_t *v)
{
    static const char *const PROBLEM[] = {
        [LP_PAIR_AGAIN] = "PAIR AGAIN",       [LP_PAIRING_FAILED] = "PAIRING FAILED",
        [LP_PAIRING_PROBLEM] = "PAIRING PROBLEM", [LP_OTHER_APP] = "OTHER APP",
        [LP_NOT_PAIRED] = "NOT PAIRED",
    };
    const pump_data_t *p = in->pump;
    memset(v, 0, sizeof *v);
    v->big = BIG_DASHES;

    if (in->pairing_step)
        bar(v, in->pairing_step);
    if (in->problem != LP_NONE)
        bar(v, PROBLEM[in->problem]);
    if (!in->link_up) {
        char b[28];
        int64_t m = (now_ms - in->link_down_since_ms) / 60000;
        if (m > 99)
            snprintf(b, sizeof b, "NO PUMP LINK >99m");
        else
            snprintf(b, sizeof b, "NO PUMP LINK %dm", (int)m);
        bar(v, b);
    }

    int64_t pn = pump_now(p, now_ms);
    if (p->have_egv)
        hhmm(v->clock, p->egv.reading_time);
    if (!p->have_egv || pn < 0) {
        snprintf(v->sub, sizeof v->sub, "%s", p->have_egv ? "SYNCING" : "NO DATA");
        bar(v, p->have_egv ? "SYNCING" : "NO DATA");
        goto tail;
    }

    int64_t age = pn - (int64_t)p->egv.reading_time;
    if (age < 0)
        age = 0;
    int age_min = age / 60 > 999 ? 999 : (int)(age / 60);
    snprintf(v->age, sizeof v->age, "%um", (unsigned)age_min % 1000);

    if (age > OLD_MAX_S) {
        snprintf(v->sub, sizeof v->sub, "LAST %s (%u MIN)", v->clock, (unsigned)age_min % 1000);
        bar(v, "NO CURRENT DATA");
        goto tail;
    }
    bool fresh = age <= FRESH_MAX_S;
    if (!fresh) {
        char b[28];
        snprintf(b, sizeof b, "OLD %d MIN", age_min);
        bar(v, b);
    }

    static const char *const SESSION[] = {[0] = "SENSOR OFF", [1] = "WARMUP", [3] = "SENSOR OFF"};
    if (p->cgm_session >= 0 && p->cgm_session != 2 && p->cgm_session <= 3) {
        snprintf(v->sub, sizeof v->sub, "%s", SESSION[p->cgm_session]);
        bar(v, v->sub);
        goto tail;
    }
    switch (p->egv.status) {
    case EGV_VALID:
        v->big = BIG_VALUE;
        if (in->mmol) {
            int tenths = (p->egv.mgdl * 10 + 9) / 18; /* mg/dL / 18, rounded to 0.1 */
            snprintf(v->digits, sizeof v->digits, "%d.%d", tenths / 10 % 100, tenths % 10);
        } else {
            snprintf(v->digits, sizeof v->digits, "%u", (unsigned)(p->egv.mgdl % 1000));
        }
        break;
    case EGV_LOW: v->big = BIG_LO; break;
    case EGV_HIGH: v->big = BIG_HI; break;
    default:
        snprintf(v->sub, sizeof v->sub, "NO CGM");
        bar(v, "NO CGM");
        goto tail;
    }
    v->outlined = !fresh;
    if (fresh && v->big == BIG_VALUE) /* a trend arrow on old data is misleading */
        v->arrow = p->have_hsm && p->hsm_for_reading == p->egv.reading_time && p->hsm.trend_icon <= 7
                       ? p->hsm.trend_icon
                       : trend_from_rate(p->egv.trend_rate);

tail:
    if (in->low_batt)
        bar(v, "LOW BATT");
    if (in->cold)
        bar(v, "COLD");
    if (!v->bar[0]) {
        snprintf(v->bar, sizeof v->bar, "PUMP OK");
        v->current = true;
    }
}

void ride_add(ride_t *r, uint32_t t, uint16_t mgdl)
{
    for (int i = 0; i < r->count; i++)
        if (r->pt[i].t == t)
            return; /* events and polling fetch the same reading */
    r->pt[r->head] = (ride_pt_t){t, mgdl};
    r->head = (r->head + 1) % RIDE_MAX;
    if (r->count < RIDE_MAX)
        r->count++;
}
