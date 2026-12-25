/* One pump connection after the link is encrypted: JPAKE, then the read-only
 * status schedule (report 2.7, 3.1, 7.3). Portable: the BLE glue and the host
 * tests drive it with notifications and a millisecond clock. */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#include "jpake.h"
#include "proto.h"

/* What the reader knows about the pump. Survives disconnects; owned by the caller. */
typedef struct {
    bool have_egv;
    egv_t egv;
    bool have_hsm;
    hsm_t hsm;
    uint32_t hsm_for_reading; /* egv.reading_time when hsm was fetched */
    bool have_clock;
    uint32_t clock_pump;   /* TimeSinceReset.currentTime */
    int64_t clock_mono_ms; /* local monotonic time it arrived */
    int cgm_session;       /* CGMStatus.sessionState, -1 unknown */
    bool have_api;
    api_version_t api;
    uint32_t serial;
    bool have_iob;
    iob_t iob;
    int64_t iob_mono_ms; /* local monotonic time the IOB arrived */
} pump_data_t;

typedef struct {
    /* Write packets in order, each with response. Returns 0 or -1. */
    int (*write)(void *u, const packets_t *p);
    int (*write_qe_clear)(void *u);
    void (*log)(void *u, const char *msg); /* may be NULL */
    void *u;
    rng_fn rng;
    void *rng_ctx;
} session_io_t;

enum sess_result {
    SESS_RUN = 0,
    SESS_PAIRED,         /* auth done with the code: store sess->jp.secret now; keep running */
    SESS_DROP_TIMEOUT,   /* no answer: disconnect, back off, retry */
    SESS_DROP_BAD_SECRET,/* JPAKE step 4 mismatch or ErrorResponse 9: erase the secret */
    SESS_DROP_OTHER_APP, /* a response to a txId we never sent */
    SESS_DROP_ERROR,     /* auth protocol error: retry with backoff */
};

#define AUTH_TIMEOUT_MS 5000
#define REQ_TIMEOUT_MS 2000
#define EGV_POLL_MS 60000
#define TSR_POLL_MS (30 * 60000)
#define MIN_GAP_MS 500 /* never more than 2 requests per second */
#define SUSPEND_PAUSE_MS 5000

typedef struct {
    session_io_t io;
    pump_data_t *data;
    jpake_t jp;
    bool authed, full_pairing;
    uint8_t txid;
    reasm_t reasm[CHR_COUNT];
    bool busy;
    enum req inflight;
    uint8_t inflight_txid;
    int64_t sent_ms;
    int tries;
    uint32_t pending; /* bit per enum req */
    bool disabled[REQ_COUNT];
    int64_t last_send_ms, next_egv_ms, next_tsr_ms, paused_until_ms;
    uint32_t qe_events;
    uint32_t sent_map[8]; /* txIds sent this session: tells a late reply from another client's */
    char last_error[48];
} session_t;

/* code != NULL: full pairing; else secret != NULL: rounds 3/4. */
int session_start(session_t *s, const session_io_t *io, pump_data_t *data, const char *code,
                  const uint8_t *secret, int64_t now_ms);
enum sess_result session_notify(session_t *s, enum chr chr, const uint8_t *pkt, size_t n, int64_t now_ms);
enum sess_result session_tick(session_t *s, int64_t now_ms);
void session_end(session_t *s);
