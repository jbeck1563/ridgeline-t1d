#include "ridelog.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

bool power_log_maybe(power_log_t *p, uint32_t ride_ms, uint32_t pump_t, int mv, int air_c)
{
    if (p->count && ride_ms - p->last_ms < POWER_LOG_EVERY_MS)
        return false;
    if (p->head < 0 || p->head >= POWER_LOG_MAX || p->count < 0 || p->count > POWER_LOG_MAX)
        p->head = p->count = 0; /* a damaged RTC copy: start the log again */
    p->pt[p->head] = (power_pt_t){pump_t, (uint16_t)(mv > 0 && mv < 65536 ? mv : 0),
                                  (int8_t)(air_c < -100 ? -100 : air_c > 127 ? 127 : air_c), 0};
    p->head = (p->head + 1) % POWER_LOG_MAX;
    if (p->count < POWER_LOG_MAX)
        p->count++;
    p->last_ms = ride_ms;
    return true;
}

typedef struct {
    char *b;
    size_t cap, n;
    bool over;
} buf_t;

static void put(buf_t *w, const char *fmt, ...)
{
    if (w->over)
        return;
    va_list ap;
    va_start(ap, fmt);
    int k = vsnprintf(w->b + w->n, w->cap - w->n, fmt, ap);
    va_end(ap);
    if (k < 0 || (size_t)k >= w->cap - w->n)
        w->over = true;
    else
        w->n += (size_t)k;
}

static bool safe_char(char c)
{
    return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '.' || c == '_' ||
           c == '+' || c == '-';
}

int ridelog_json(const ride_rec_t *r, const char *device, const char *fw, char *out, size_t cap)
{
    if (!cap)
        return -1;
    buf_t w = {out, cap, 0, false};
    const ride_stats_t *s = &r->stats;
    put(&w, "{\"v\":%d,\"id\":\"", RIDELOG_VERSION);
    for (int i = 0; i < 8; i++)
        put(&w, "%02x", r->id[i]);
    put(&w, "\",\"device\":\"%.12s\",\"fw\":\"", device);
    for (int i = 0; fw[i] && i < 32; i++)
        if (safe_char(fw[i]))
            put(&w, "%c", fw[i]);
    put(&w, "\",\"stats\":{\"rideMs\":%lu,\"linkUpMs\":%lu,\"longestGapMs\":%lu,\"connects\":%u,\"drops\":%u,"
            "\"readings\":%u,\"lowAlerts\":%u,\"resets\":%u,\"powerLost\":%u",
        (unsigned long)s->ride_ms, (unsigned long)s->link_up_ms, (unsigned long)s->longest_gap_ms, s->connects,
        s->drops, s->readings, s->low_alerts, s->resets, s->power_lost);
    if (s->rssi_n)
        put(&w, ",\"rssiMin\":%d,\"rssiAvg\":%d,\"rssiLast\":%d,\"rssiN\":%u", s->rssi_min,
            (int)(s->rssi_sum / s->rssi_n), s->rssi_last, s->rssi_n);
    if (s->vbat_min_mv)
        put(&w, ",\"vbatMinMv\":%u", s->vbat_min_mv);
    if (s->air_min_c != 127)
        put(&w, ",\"airMinC\":%d", s->air_min_c);
    put(&w, "},\"glucose\":[");
    const ride_t *g = &r->ride;
    int gn = g->count >= 0 && g->count <= RIDE_MAX && g->head >= 0 && g->head < RIDE_MAX ? g->count : 0;
    for (int i = 0, first = gn < RIDE_MAX ? 0 : g->head; i < gn; i++) {
        const ride_pt_t *q = &g->pt[(first + i) % RIDE_MAX];
        put(&w, "%s[%lu,%u]", i ? "," : "", (unsigned long)q->t, q->mgdl);
    }
    put(&w, "],\"power\":[");
    const power_log_t *p = &r->power;
    int pn = p->count >= 0 && p->count <= POWER_LOG_MAX && p->head >= 0 && p->head < POWER_LOG_MAX ? p->count : 0;
    for (int i = 0, first = pn < POWER_LOG_MAX ? 0 : p->head; i < pn; i++) {
        const power_pt_t *q = &p->pt[(first + i) % POWER_LOG_MAX];
        put(&w, "%s[%lu,%u,%d]", i ? "," : "", (unsigned long)q->t, q->vbat_mv, q->air_c);
    }
    put(&w, "]}");
    if (w.over) {
        out[0] = 0;
        return -1;
    }
    return (int)w.n;
}

static int hexval(char c)
{
    return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}

bool form_decode(char *s)
{
    char *o = s;
    for (; *s; s++) {
        int c = (unsigned char)*s;
        if (c == '+') {
            c = ' ';
        } else if (c == '%') {
            int hi = hexval(s[1]), lo = hi < 0 ? -1 : hexval(s[2]);
            if (lo < 0)
                return false;
            c = hi * 16 + lo;
            s += 2;
        }
        if (c < 0x20 || c == 0x7f)
            return false;
        *o++ = (char)c;
    }
    *o = 0;
    return true;
}

const char *upload_cfg_check(const char *ssid, const char *pass, const char *url, const char *token)
{
    size_t sl = strlen(ssid), pl = strlen(pass), ul = strlen(url), tl = strlen(token);
    if (sl < 1 || sl > 32)
        return "The Wi-Fi name must be 1 to 32 characters.";
    if (pl && (pl < 8 || pl > 63))
        return "The Wi-Fi password must be 8 to 63 characters (or empty for an open network).";
    size_t skip = !strncmp(url, "https://", 8) ? 8 : !strncmp(url, "http://", 7) ? 7 : 0;
    if (!skip || ul > 128 || ul == skip || url[skip] == '/' || strchr(url, ' '))
        return "The Ridgeline address must start with https:// or http://, e.g. https://ridgeline.example/reader/rides.";
    if (tl < 1 || tl > 128)
        return "The upload token must be 1 to 128 characters.";
    for (size_t i = 0; i < tl; i++)
        if (token[i] < 0x21 || token[i] > 0x7e)
            return "The upload token must be printable characters without spaces.";
    return NULL;
}
