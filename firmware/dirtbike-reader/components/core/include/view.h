/* What the screen shows, from pump data and link state (report 7.1, 7.2, 8).
 * Pure function of its inputs and a monotonic clock, so it is host-tested. */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#include "session.h"

#define FRESH_MAX_S (6 * 60)  /* age <= 6 min: current */
#define OLD_MAX_S (15 * 60)   /* 6 < age <= 15 min: outlined, OLD bar; above: value removed */
#define IOB_FRESH_MS (6 * 60 * 1000) /* IOB is asked with every reading (60 s poll): older shows "--" */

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
    bool have_batt;   /* batt_pct is known */
    int batt_pct;     /* reader battery 0-100 %: Rev A from the smoothed voltage, Rev B the fuel gauge */
    bool mmol;
    int low_mgdl;     /* LOW GLUCOSE threshold (setup page), 0 = LOW_DEFAULT_MGDL */
    bool off_armed;   /* one 3 s hold done: a second one turns the reader off */
} ui_in_t;

/* Glucose alert screens (moonshot G1, G2; screen only, the captain's call). Display only:
 * pump and CGM alarms stay primary, and nothing here suggests a treatment.
 * LOW: a shown value at or below the threshold in the shown units, LO, or the pump's own
 * LOW alert icon for this reading: the whole screen inverts.
 * FALLING: double-down arrow on a fresh value under FALL_EMPH_MGDL: inverted bar.
 * HIGH: HI, or the pump's HIGH alert icon for this reading: inverted bar. */
#define LOW_DEFAULT_MGDL 70  /* 3.9 mmol/L */
#define LOW_MIN_MGDL 54      /* setup page range: 3.0 ... */
#define LOW_MAX_MGDL 108     /* ... 6.0 mmol/L */
#define FALL_EMPH_MGDL 99    /* 5.5 mmol/L */
#define ALERT_ICON_LOW 16    /* HomeScreenMirror cgmAlertIcon (report 3); confirm at M3 */
#define ALERT_ICON_HIGH 17
#define RIDE_LO_MGDL 39      /* LO and HI are plotted at the graph's floor and ceiling */
#define RIDE_HI_MGDL 401

enum big_kind { BIG_VALUE, BIG_LO, BIG_HI, BIG_DASHES };
enum glu_alert { GA_NONE, GA_LOW, GA_FALLING, GA_HIGH };

typedef struct {
    enum big_kind big;
    char digits[6];   /* "12.4" / "245" when big == BIG_VALUE */
    bool outlined;    /* OLD: digits drawn hollow */
    int arrow;        /* 0 none, 1 double up ... 7 double down (HomeScreenMirror codes) */
    char clock[6];    /* reading time "14:32" on the pump clock, "" if none */
    char now[6];      /* the pump clock now, "" if unknown: a frozen screen shows two clocks */
    char iob[8];      /* insulin on board "2.4U", "--" if missing or older than IOB_FRESH_MS */
    char batt[5];     /* reader battery "78%", "" if unknown */
    enum glu_alert alert;
    char age[8];      /* "2m", "" if unknown */
    char bar[28];     /* status bar problem text, or "PUMP OK" */
    bool bar_alert;   /* inverted bar */
    char sub[32];     /* small second line under the value, may be "" */
    bool current;     /* the "everything fine" state: transitions in/out force a full refresh */
} view_t;

/* mg/dL to tenths of mmol/L, rounded half up: what the screen shows. */
int mmol_tenths(int mgdl);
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
/* After a reset the buffer comes back from RTC memory (store.c); once the pump clock is known,
 * drop points it calls the future (another pump, or its clock was set back). */
void ride_prune_future(ride_t *r, uint32_t pump_now);
