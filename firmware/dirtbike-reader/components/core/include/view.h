/* What the screen shows, from pump data and link state (report 7.1, 7.2, 8).
 * Pure function of its inputs and a monotonic clock, so it is host-tested. */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#include "session.h"

#define FRESH_MAX_S (6 * 60)  /* age <= 6 min: current */
#define OLD_MAX_S (15 * 60)   /* 6 < age <= 15 min: outlined, OLD bar; above: value removed */

enum link_problem {
    LP_NONE,
    LP_PAIR_AGAIN,       /* stored secret rejected; needs the setup page */
    LP_PAIRING_FAILED,   /* 3 auth failures in 120 s during a code pairing */
    LP_PAIRING_PROBLEM,  /* 5 consecutive auth failures with the stored secret; still retrying */
    LP_OTHER_APP,
    LP_NOT_PAIRED,       /* no secret and no code: hold the button at boot */
};

typedef struct {
    const pump_data_t *pump;
    bool link_up;
    int64_t link_down_since_ms; /* valid when !link_up */
    enum link_problem problem;
    const char *pairing_step;   /* non-NULL while a code pairing runs: "BONDING", "JPAKE 1/4"... */
    bool low_batt, cold;
    bool mmol;
} ui_in_t;

enum big_kind { BIG_VALUE, BIG_LO, BIG_HI, BIG_DASHES };

typedef struct {
    enum big_kind big;
    char digits[6];   /* "12.4" / "245" when big == BIG_VALUE */
    bool outlined;    /* OLD: digits drawn hollow */
    int arrow;        /* 0 none, 1 double up ... 7 double down (HomeScreenMirror codes) */
    char clock[6];    /* reading time "14:32" on the pump clock, "" if none */
    char age[8];      /* "2m", "" if unknown */
    char bar[28];     /* status bar problem text, or "PUMP OK" */
    bool bar_alert;   /* inverted bar */
    char sub[32];     /* small second line under the value, may be "" */
    bool current;     /* the "everything fine" state: transitions in/out force a full refresh */
} view_t;

/* Pump clock "now", or -1 if unknown. */
int64_t pump_now(const pump_data_t *p, int64_t now_ms);
void view_compute(const ui_in_t *in, int64_t now_ms, view_t *v);
/* ControlX2 trend-rate mapping (report 3), fallback when HomeScreenMirror is absent. */
int trend_from_rate(int8_t rate);

/* Ride graph ring buffer (report 7.5): readings keyed by pump time, deduplicated. */
#define RIDE_MAX 144
typedef struct { uint32_t t; uint16_t mgdl; } ride_pt_t;
typedef struct {
    ride_pt_t pt[RIDE_MAX];
    int head, count;
} ride_t;
void ride_add(ride_t *r, uint32_t t, uint16_t mgdl);
