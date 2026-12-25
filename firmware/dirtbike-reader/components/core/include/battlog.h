/* Battery log: a ring of 20-byte records in flash, for the full discharge curve of a run away from
 * the PC. One sector is erased only when the ring enters it, so each sector sees one erase per
 * turn of the ring. The flash is behind battlog_io_t, so the host tests run the same code. */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define BATTLOG_SECTOR 4096
#define BATTLOG_REC_SIZE 20
#define BATTLOG_PER_SECTOR (BATTLOG_SECTOR / BATTLOG_REC_SIZE)

enum battlog_event { BL_PERIODIC, BL_BOOT, BL_USB, BL_LOWBATT, BL_OFF, BL_EVENTS };
#define BATTLOG_CHG_UNKNOWN 0xFF /* the board has no charger status (Rev A) */

typedef struct {
    uint32_t seq;      /* set by battlog_append; slot = seq % capacity */
    uint32_t uptime_s; /* since the last boot */
    uint32_t pump_s;   /* pump clock, seconds since 2008-01-01; 0 = not known yet */
    uint16_t mv;       /* 0 = the reading failed */
    uint8_t pct;       /* as the top bar shows it; 0xFF = none */
    uint8_t event;     /* enum battlog_event */
    uint8_t charger;   /* Rev B enum chg_state, or BATTLOG_CHG_UNKNOWN */
    bool usb, link;
    uint8_t reset;     /* BL_BOOT: the esp_reset_reason_t, 0..15; 0 elsewhere and in older logs */
} battlog_rec_t;

typedef struct {
    bool (*read)(uint32_t off, void *buf, size_t len);
    bool (*write)(uint32_t off, const void *buf, size_t len);
    bool (*erase)(uint32_t off, size_t len);
} battlog_io_t;

typedef struct {
    const battlog_io_t *io;
    uint32_t cap;  /* records */
    uint32_t next; /* seq of the next record */
} battlog_t;

void battlog_encode(const battlog_rec_t *r, uint8_t out[BATTLOG_REC_SIZE]);
bool battlog_decode(const uint8_t in[BATTLOG_REC_SIZE], battlog_rec_t *r); /* false: blank or damaged */

/* Finds the newest record. Anything else in the area (blank, torn, foreign) is ignored. */
bool battlog_open(battlog_t *l, const battlog_io_t *io, uint32_t sectors);
bool battlog_append(battlog_t *l, battlog_rec_t *r);
/* Records are l->next - cap .. l->next - 1 at most; false for one that is gone or damaged. */
uint32_t battlog_first(const battlog_t *l);
bool battlog_read(const battlog_t *l, uint32_t seq, battlog_rec_t *r);
bool battlog_clear(battlog_t *l);

#define BATTLOG_CSV_HEADER "batlog,seq,event,uptime_s,pump_time,mv,pct,usb,charger,link,reset"
#define BATTLOG_CSV_MAX 112
int battlog_csv(const battlog_rec_t *r, char *out, size_t cap); /* one row, no newline */

/* Name of an esp_reset_reason_t; "?" outside the list. */
const char *reset_name(int r);

/* Serial command line: feed received bytes; a complete line gives a command. */
enum battlog_cmd { BLC_NONE, BLC_DUMP, BLC_CLEAR };
typedef struct {
    char buf[16];
    size_t len;
} battlog_line_t;
enum battlog_cmd battlog_cmd_feed(battlog_line_t *l, char c);
