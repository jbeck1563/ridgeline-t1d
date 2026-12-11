/* Ride summary and link telemetry (moonshot G5, W12): enough to tell body blocking, range,
 * vibration resets and pump-side drops apart after a ride. Kept in RTC memory while riding (it
 * survives watchdog, panic and brown-out resets), written to NVS once at power-off, shown on
 * the setup page. Portable: the firmware feeds it, the host tests check it. */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define STATS_VERSION 1

typedef struct {
    uint8_t version;
    bool was_up, ever_up, was_low;
    uint32_t ride_ms;        /* powered and riding */
    uint32_t link_up_ms;     /* with the pump link up */
    uint32_t gap_ms;         /* the current link-down period, once the link has been up */
    uint32_t longest_gap_ms; /* longest link-down period between two links */
    uint16_t connects, drops;
    uint16_t readings, low_alerts;
    int16_t rssi_min, rssi_last; /* dBm; 0 = no sample */
    int32_t rssi_sum;
    uint16_t rssi_n;
    uint16_t vbat_min_mv;    /* 0 = no sample */
    int8_t air_min_c;
    uint8_t resets;          /* unplanned resets during the ride (watchdog, panic, brown-out) */
    uint8_t power_lost;      /* hold-up stops (G9) */
} ride_stats_t;

void stats_start(ride_stats_t *s);
/* Every main-loop pass: dt_ms since the last call, the link now. Counts drops and connects. */
void stats_tick(ride_stats_t *s, bool link_up, uint32_t dt_ms);
void stats_rssi(ride_stats_t *s, int rssi);
void stats_reading(ride_stats_t *s);
/* The LOW GLUCOSE screen now: counts entries, not minutes. */
void stats_low(ride_stats_t *s, bool low_now);
void stats_power(ride_stats_t *s, int mv, int air_c);
/* One line of plain text for the setup page and the log. */
void stats_format(const ride_stats_t *s, char *out, size_t n);
