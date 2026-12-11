#include "stats.h"

#include <stdio.h>
#include <string.h>

void stats_start(ride_stats_t *s)
{
    memset(s, 0, sizeof *s);
    s->version = STATS_VERSION;
    s->air_min_c = 127;
}

void stats_tick(ride_stats_t *s, bool up, uint32_t dt)
{
    s->ride_ms += dt;
    if (up) {
        s->link_up_ms += dt;
        if (!s->was_up)
            s->connects++;
        s->gap_ms = 0;
        s->ever_up = true;
    } else {
        if (s->was_up)
            s->drops++; /* also after a reset mid-ride: the link went down with it */
        if (s->ever_up) {
            s->gap_ms += dt;
            if (s->gap_ms > s->longest_gap_ms)
                s->longest_gap_ms = s->gap_ms;
        }
    }
    s->was_up = up;
}

void stats_rssi(ride_stats_t *s, int rssi)
{
    if (rssi >= 0 || rssi < -127) /* 127 = not available */
        return;
    if (!s->rssi_n || rssi < s->rssi_min)
        s->rssi_min = (int16_t)rssi;
    s->rssi_last = (int16_t)rssi;
    s->rssi_sum += rssi;
    s->rssi_n++;
}

void stats_reading(ride_stats_t *s) { s->readings++; }

void stats_low(ride_stats_t *s, bool low)
{
    if (low && !s->was_low)
        s->low_alerts++;
    s->was_low = low;
}

void stats_power(ride_stats_t *s, int mv, int air_c)
{
    if (mv > 0 && (!s->vbat_min_mv || mv < s->vbat_min_mv))
        s->vbat_min_mv = (uint16_t)mv;
    if (air_c < s->air_min_c)
        s->air_min_c = (int8_t)(air_c < -100 ? -100 : air_c);
}

void stats_format(const ride_stats_t *s, char *out, size_t n)
{
    unsigned m = s->ride_ms / 60000, up = s->ride_ms ? (unsigned)((uint64_t)s->link_up_ms * 100 / s->ride_ms) : 0;
    int k = snprintf(out, n, "%u h %02u min, link up %u%%, %u drops, longest gap %u min %02u s, %u readings, "
                             "%u low alerts",
                     m / 60, m % 60, up, s->drops, (unsigned)(s->longest_gap_ms / 60000),
                     (unsigned)(s->longest_gap_ms / 1000 % 60), s->readings, s->low_alerts);
    if (k < 0 || (size_t)k >= n)
        return;
    if (s->rssi_n)
        k += snprintf(out + k, n - (size_t)k, ", RSSI min %d avg %d dBm", s->rssi_min, (int)(s->rssi_sum / s->rssi_n));
    if (k < 0 || (size_t)k >= n)
        return;
    if (s->vbat_min_mv)
        k += snprintf(out + k, n - (size_t)k, ", battery min %u.%02u V", s->vbat_min_mv / 1000u, s->vbat_min_mv % 1000u / 10);
    if (k < 0 || (size_t)k >= n)
        return;
    if (s->air_min_c != 127)
        k += snprintf(out + k, n - (size_t)k, ", air min %d C", s->air_min_c);
    if (k < 0 || (size_t)k >= n)
        return;
    snprintf(out + k, n - (size_t)k, ", %u resets, %u power losses", s->resets, s->power_lost);
}
