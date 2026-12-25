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

int mmol_tenths(int mgdl) { return (mgdl * 10 + 9) / 18; /* mg/dL / 18, rounded to 0.1 */ }

/* CGMStatus.sessionState (report 3): 0 stopped, 1 start pending, 2 active, 3 stop pending.
 * Captured on G6; a G7 may use the states differently (moonshot W13), so the state only
 * explains a missing reading and never hides one the pump itself shows. */
static const char *sensor_reason(int session)
{
    switch (session) {
    case 0: case 3: return "SENSOR OFF";
    case 1: return "WARMUP";
    default: return NULL; /* active, unknown (-1) or a state this firmware does not know */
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

    if (in->off_armed)
        bar(v, "HOLD AGAIN = OFF");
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

    if (p->have_iob && now_ms - p->iob_mono_ms <= IOB_FRESH_MS) {
        uint32_t t = (p->iob.milliunits + 50) / 100; /* tenths of a unit, rounded half up */
        snprintf(v->iob, sizeof v->iob, "%u.%uU", (unsigned)(t / 10 % 1000), (unsigned)(t % 10));
    } else {
        snprintf(v->iob, sizeof v->iob, "--");
    }

    if (in->have_batt)
        snprintf(v->batt, sizeof v->batt, "%d%%", in->batt_pct < 0 ? 0 : in->batt_pct > 100 ? 100 : in->batt_pct);

    int64_t pn = pump_now(p, now_ms);
    if (pn >= 0)
        hhmm(v->now, (uint32_t)pn);
    bool timed = p->have_egv && p->egv.reading_time != 0; /* 0: the pump has no reading (W14) */
    if (timed)
        hhmm(v->clock, p->egv.reading_time);
    if (!p->have_egv || pn < 0) {
        snprintf(v->sub, sizeof v->sub, "%s", p->have_egv ? "SYNCING" : "NO DATA");
        bar(v, p->have_egv ? "SYNCING" : "NO DATA");
        goto tail;
    }

    const char *sensor = sensor_reason(p->cgm_session);
    int st = p->egv.status;
    if (!timed || (st != EGV_VALID && st != EGV_LOW && st != EGV_HIGH)) {
        snprintf(v->sub, sizeof v->sub, "%s", sensor ? sensor : "NO CGM");
        bar(v, v->sub);
        goto tail;
    }

    int64_t age = pn - (int64_t)p->egv.reading_time;
    if (age < 0)
        age = 0;
    int64_t age_min = age / 60;
    if (age_min > 999)
        snprintf(v->age, sizeof v->age, ">999m");
    else
        snprintf(v->age, sizeof v->age, "%um", (unsigned)age_min % 1000u);

    if (age > OLD_MAX_S) {
        if (sensor) /* the sensor's reason first (W14) */
            snprintf(v->sub, sizeof v->sub, "%s", sensor);
        else if (age_min > 999)
            snprintf(v->sub, sizeof v->sub, "LAST %s (>999 MIN)", v->clock);
        else
            snprintf(v->sub, sizeof v->sub, "LAST %s (%u MIN)", v->clock, (unsigned)age_min % 1000u);
        bar(v, sensor ? sensor : "NO CURRENT DATA");
        goto tail;
    }
    bool fresh = age <= FRESH_MAX_S;
    if (!fresh) {
        char b[28];
        snprintf(b, sizeof b, "OLD %d MIN", (int)age_min);
        bar(v, b);
    }

    if (st == EGV_VALID) {
        v->big = BIG_VALUE;
        if (in->mmol) {
            unsigned tenths = (unsigned)mmol_tenths(p->egv.mgdl);
            snprintf(v->digits, sizeof v->digits, "%u.%u", tenths / 10 % 100, tenths % 10);
        } else {
            snprintf(v->digits, sizeof v->digits, "%u", (unsigned)(p->egv.mgdl % 1000));
        }
    } else {
        v->big = st == EGV_LOW ? BIG_LO : BIG_HI;
    }
    v->outlined = !fresh;
    if (fresh && v->big == BIG_VALUE) /* a trend arrow on old data is misleading */
        v->arrow = p->have_hsm && p->hsm_for_reading == p->egv.reading_time && p->hsm.trend_icon <= 7
                       ? p->hsm.trend_icon
                       : trend_from_rate(p->egv.trend_rate);

    /* Glucose alerts on a shown value (G1, G2): never PUMP OK beside them. */
    int low = in->low_mgdl > 0 ? in->low_mgdl : LOW_DEFAULT_MGDL;
    bool icon = p->have_hsm && p->hsm_for_reading == p->egv.reading_time; /* the icon is for this reading */
    bool at_low = v->big == BIG_VALUE && (in->mmol ? mmol_tenths(p->egv.mgdl) <= mmol_tenths(low)
                                                   : p->egv.mgdl <= low);
    if (v->big == BIG_LO || at_low || (icon && p->hsm.alert_icon == ALERT_ICON_LOW)) {
        v->alert = GA_LOW;
        bar(v, "LOW GLUCOSE");
    } else if (fresh && v->arrow == 7 && v->big == BIG_VALUE && p->egv.mgdl < FALL_EMPH_MGDL) {
        v->alert = GA_FALLING;
        bar(v, "FALLING FAST");
    } else if (v->big == BIG_HI || (icon && p->hsm.alert_icon == ALERT_ICON_HIGH)) {
        v->alert = GA_HIGH;
        bar(v, "HIGH GLUCOSE");
    }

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

void ride_prune_future(ride_t *r, uint32_t now)
{
    ride_pt_t keep[RIDE_MAX];
    int k = 0, first = r->count < RIDE_MAX ? 0 : r->head; /* oldest first, so overwrite order holds */
    for (int i = 0; i < r->count; i++) {
        const ride_pt_t *q = &r->pt[(first + i) % RIDE_MAX];
        if (q->t <= now + 300) /* one reading interval of slack */
            keep[k++] = *q;
    }
    memcpy(r->pt, keep, sizeof keep[0] * (size_t)k);
    r->count = k;
    r->head = k % RIDE_MAX;
}
