#include "battlog.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

#include "proto.h" /* crc16 */

#define VERSION 1
#define FLAG_USB 1
#define FLAG_LINK 2
#define PUMP_EPOCH 1199145600 /* 2008-01-01 in Unix time */

static void put32(uint8_t *p, uint32_t v)
{
    for (int i = 0; i < 4; i++)
        p[i] = (uint8_t)(v >> (8 * i));
}

static uint32_t get32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

void battlog_encode(const battlog_rec_t *r, uint8_t out[BATTLOG_REC_SIZE])
{
    put32(out, r->seq);
    put32(out + 4, r->uptime_s);
    put32(out + 8, r->pump_s);
    out[12] = (uint8_t)r->mv;
    out[13] = (uint8_t)(r->mv >> 8);
    out[14] = r->pct;
    out[15] = (uint8_t)(VERSION << 4 | r->event);
    out[16] = r->charger;
    out[17] = (uint8_t)((r->usb ? FLAG_USB : 0) | (r->link ? FLAG_LINK : 0) | r->reset << 4);
    uint16_t crc = crc16(out, 18);
    out[18] = (uint8_t)crc;
    out[19] = (uint8_t)(crc >> 8);
}

bool battlog_decode(const uint8_t in[BATTLOG_REC_SIZE], battlog_rec_t *r)
{
    if (in[15] >> 4 != VERSION || (in[15] & 15) >= BL_EVENTS || crc16(in, 18) != (in[18] | in[19] << 8))
        return false;
    *r = (battlog_rec_t){.seq = get32(in), .uptime_s = get32(in + 4), .pump_s = get32(in + 8),
                         .mv = (uint16_t)(in[12] | in[13] << 8), .pct = in[14], .event = in[15] & 15,
                         .charger = in[16], .usb = in[17] & FLAG_USB, .link = in[17] & FLAG_LINK,
                         .reset = in[17] >> 4};
    return true;
}

static uint32_t offset(uint32_t slot)
{
    return slot / BATTLOG_PER_SECTOR * BATTLOG_SECTOR + slot % BATTLOG_PER_SECTOR * BATTLOG_REC_SIZE;
}

bool battlog_read(const battlog_t *l, uint32_t seq, battlog_rec_t *r)
{
    uint8_t b[BATTLOG_REC_SIZE];
    return l->io->read(offset(seq % l->cap), b, sizeof b) && battlog_decode(b, r) && r->seq == seq;
}

bool battlog_open(battlog_t *l, const battlog_io_t *io, uint32_t sectors)
{
    *l = (battlog_t){.io = io, .cap = sectors * BATTLOG_PER_SECTOR};
    for (uint32_t slot = 0; slot < l->cap; slot++) {
        uint8_t b[BATTLOG_REC_SIZE];
        battlog_rec_t r;
        if (!io->read(offset(slot), b, sizeof b))
            return false;
        /* seq must belong to this slot: leftovers of another use of the flash do not pass */
        if (battlog_decode(b, &r) && r.seq % l->cap == slot && r.seq >= l->next)
            l->next = r.seq + 1;
    }
    return true;
}

bool battlog_append(battlog_t *l, battlog_rec_t *r)
{
    uint8_t b[BATTLOG_REC_SIZE];
    for (;; l->next++) { /* past slots that are not blank (a write torn by a power loss) */
        uint32_t slot = l->next % l->cap;
        if (slot % BATTLOG_PER_SECTOR == 0) {
            if (!l->io->erase(offset(slot), BATTLOG_SECTOR))
                return false;
            break;
        }
        if (!l->io->read(offset(slot), b, sizeof b))
            return false;
        size_t i = 0;
        while (i < sizeof b && b[i] == 0xFF)
            i++;
        if (i == sizeof b)
            break;
    }
    r->seq = l->next;
    battlog_encode(r, b);
    if (!l->io->write(offset(l->next % l->cap), b, sizeof b))
        return false;
    l->next++;
    return true;
}

uint32_t battlog_first(const battlog_t *l) { return l->next > l->cap ? l->next - l->cap : 0; }

bool battlog_clear(battlog_t *l)
{
    if (!l->io->erase(0, l->cap / BATTLOG_PER_SECTOR * BATTLOG_SECTOR))
        return false;
    l->next = 0;
    return true;
}

const char *reset_name(int r)
{
    static const char *const N[] = {"unknown", "power-on", "external", "software", "panic", "interrupt watchdog",
                                    "task watchdog", "other watchdog", "deep-sleep wake", "brown-out", "SDIO",
                                    "USB", "JTAG", "eFuse", "power glitch", "CPU lockup"};
    return r >= 0 && r < (int)(sizeof N / sizeof N[0]) ? N[r] : "?";
}

int battlog_csv(const battlog_rec_t *r, char *out, size_t cap)
{
    static const char *const EVENT[] = {"", "boot", "usb", "lowbatt", "off"};
    static const char *const CHARGER[] = {"done_or_off", "charging", "fault", "latched_fault"};
    char when[24] = "", mv[8] = "", pct[8] = "";
    if (r->pump_s) {
        time_t t = (time_t)r->pump_s + PUMP_EPOCH;
        /* the pump clock is local time already */
        strftime(when, sizeof when, "%Y-%m-%d %H:%M:%S", gmtime(&t));
    }
    if (r->mv)
        snprintf(mv, sizeof mv, "%u", r->mv);
    if (r->pct != 0xFF)
        snprintf(pct, sizeof pct, "%u", r->pct);
    return snprintf(out, cap, "batlog,%lu,%s,%lu,%s,%s,%s,%d,%s,%d,%s", (unsigned long)r->seq, EVENT[r->event],
                    (unsigned long)r->uptime_s, when, mv, pct, r->usb, r->charger < 4 ? CHARGER[r->charger] : "",
                    r->link, r->reset ? reset_name(r->reset) : "");
}

enum battlog_cmd battlog_cmd_feed(battlog_line_t *l, char c)
{
    if (c != '\n' && c != '\r') {
        if (l->len < sizeof l->buf) /* a full buffer matches no command */
            l->buf[l->len++] = c;
        return BLC_NONE;
    }
    size_t n = l->len;
    l->len = 0;
    if (n == 6 && !memcmp(l->buf, "batlog", 6))
        return BLC_DUMP;
    if (n == 12 && !memcmp(l->buf, "batlog clear", 12))
        return BLC_CLEAR;
    return BLC_NONE;
}
