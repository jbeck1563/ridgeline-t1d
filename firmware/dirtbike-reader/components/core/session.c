#include "session.h"

#include <stdio.h>
#include <string.h>

/* Send order when several requests are due: clock and reading first. */
static const enum req PRIORITY[] = {REQ_TIME_SINCE_RESET, REQ_EGV, REQ_HOME_SCREEN,
                                    REQ_CGM_STATUS, REQ_IOB, REQ_API_VERSION, REQ_PUMP_VERSION};

static void logf_(session_t *s, const char *msg)
{
    snprintf(s->last_error, sizeof s->last_error, "%s", msg);
    if (s->io.log)
        s->io.log(s->io.u, msg);
}

static int send_req(session_t *s, enum req r, const uint8_t *cargo, size_t len, int64_t now)
{
    packets_t p;
    uint8_t tx = s->txid++;
    if (req_encode(r, tx, cargo, len, &p) || s->io.write(s->io.u, &p))
        return -1;
    s->sent_map[tx >> 5] |= 1u << (tx & 31);
    uint8_t old = (uint8_t)(tx + 128); /* forget sends 128 ago, so the map never fills after a txId wrap */
    s->sent_map[old >> 5] &= ~(1u << (old & 31));
    s->busy = true;
    s->inflight = r;
    s->inflight_txid = tx;
    s->sent_ms = s->last_send_ms = now;
    return 0;
}

static int send_auth(session_t *s, int64_t now)
{
    enum req r;
    uint8_t cargo[167];
    size_t len;
    if (jpake_next(&s->jp, &r, cargo, &len))
        return -1;
    s->tries = 1;
    return send_req(s, r, cargo, len, now);
}

int session_start(session_t *s, const session_io_t *io, pump_data_t *data, const char *code,
                  const uint8_t *secret, int64_t now_ms)
{
    memset(s, 0, sizeof *s);
    s->io = *io;
    s->data = data;
    for (int i = 0; i < CHR_COUNT; i++)
        reasm_reset(&s->reasm[i]);
    s->full_pairing = code != NULL;
    int ret = code ? jpake_start_code(&s->jp, code, io->rng, io->rng_ctx)
                   : jpake_start_secret(&s->jp, secret, io->rng, io->rng_ctx);
    if (ret || send_auth(s, now_ms))
        return -1;
    return 0;
}

void session_end(session_t *s)
{
    jpake_free(&s->jp);
    for (int i = 0; i < CHR_COUNT; i++)
        reasm_reset(&s->reasm[i]);
    s->busy = false;
}

static void on_authed(session_t *s, int64_t now)
{
    s->authed = true;
    s->pending = 1u << REQ_TIME_SINCE_RESET | 1u << REQ_EGV | 1u << REQ_HOME_SCREEN | 1u << REQ_IOB | 1u << REQ_CGM_STATUS;
    if (!s->data->have_api)
        s->pending |= 1u << REQ_API_VERSION | 1u << REQ_PUMP_VERSION;
    s->next_egv_ms = now + EGV_POLL_MS;
    s->next_tsr_ms = now + TSR_POLL_MS;
}

static void on_status(session_t *s, const msg_t *m, int64_t now)
{
    pump_data_t *d = s->data;
    bool ok = false;
    switch (s->inflight) {
    case REQ_EGV: ok = parse_egv(m, &d->egv); d->have_egv |= ok; break;
    case REQ_HOME_SCREEN:
        ok = parse_hsm(m, &d->hsm);
        if (ok) {
            d->have_hsm = true;
            d->hsm_for_reading = d->egv.reading_time;
        }
        break;
    case REQ_TIME_SINCE_RESET: {
        tsr_t t;
        ok = parse_tsr(m, &t);
        if (ok) {
            d->have_clock = true;
            d->clock_pump = t.pump_time;
            d->clock_mono_ms = now;
        }
        break;
    }
    case REQ_CGM_STATUS: {
        cgm_status_t c;
        ok = parse_cgm_status(m, &c);
        if (ok)
            d->cgm_session = c.session_state;
        break;
    }
    case REQ_API_VERSION: ok = parse_api_version(m, &d->api); d->have_api |= ok; break;
    case REQ_PUMP_VERSION: {
        pump_version_t v;
        ok = parse_pump_version(m, &v);
        if (ok)
            d->serial = v.serial;
        break;
    }
    case REQ_IOB:
        ok = parse_iob(m, &d->iob);
        if (ok) {
            d->have_iob = true;
            d->iob_mono_ms = now;
        }
        break;
    default: break;
    }
    if (!ok) /* short or odd cargo: drop it, keep the link (report 10 #10) */
        logf_(s, "unparsed status response");
}

enum sess_result session_notify(session_t *s, enum chr chr, const uint8_t *pkt, size_t n, int64_t now)
{
    if (chr == CHR_QUALIFYING_EVENTS) {
        if (n < 4)
            return SESS_RUN;
        uint32_t ev = pkt[0] | pkt[1] << 8 | pkt[2] << 16 | (uint32_t)pkt[3] << 24;
        s->qe_events |= ev;
        if (s->authed) {
            if (ev & QE_CGM_CHANGE)
                s->pending |= 1u << REQ_CGM_STATUS | 1u << REQ_EGV | 1u << REQ_HOME_SCREEN | 1u << REQ_IOB;
            if (ev & QE_HOME_SCREEN_CHANGE)
                s->pending |= 1u << REQ_EGV | 1u << REQ_HOME_SCREEN | 1u << REQ_IOB;
            if (ev & QE_TIME_CHANGE)
                s->pending |= 1u << REQ_TIME_SINCE_RESET;
            if (ev & QE_COMMS_SUSPENDED)
                s->paused_until_ms = now + SUSPEND_PAUSE_MS;
            if (ev)
                s->io.write_qe_clear(s->io.u);
        }
        return SESS_RUN;
    }
    if (chr != CHR_CURRENT_STATUS && chr != CHR_AUTHORIZATION)
        return SESS_RUN; /* HISTORY_LOG / CONTROL*: subscribed only, never used */

    msg_t m;
    int r = reasm_feed(&s->reasm[chr], pkt, n, &m);
    if (r == REASM_ERR)
        logf_(s, "bad frame (crc/length)");
    if (r != REASM_DONE)
        return SESS_RUN;

    if (!s->busy || m.txid != s->inflight_txid) {
        if (s->sent_map[m.txid >> 5] & 1u << (m.txid & 31))
            return SESS_RUN; /* late reply to a request we already gave up on */
        logf_(s, "reply to a txId we never sent: other app");
        return SESS_DROP_OTHER_APP;
    }

    error_resp_t e;
    if (parse_error(&m, &e)) {
        s->busy = false;
        char b[48];
        snprintf(b, sizeof b, "ErrorResponse %u to %s", e.error_code, REQ_INFO[s->inflight].name);
        logf_(s, b);
        if (!s->authed) /* 9 = invalid authentication: the stored secret or the code is wrong */
            return e.error_code == 9 ? SESS_DROP_BAD_SECRET : SESS_DROP_ERROR;
        if (e.error_code == 9) /* after login: reconnect; round 4 then proves or disproves the secret */
            return SESS_DROP_ERROR;
        s->disabled[s->inflight] = true; /* drop that request type for this session */
        return SESS_RUN;
    }
    if (REQ_INFO[s->inflight].chr != chr || m.opcode != (uint8_t)(REQ_INFO[s->inflight].opcode + 1)) {
        logf_(s, "unexpected opcode");
        return SESS_RUN; /* the request timeout handles it */
    }
    s->busy = false;

    if (!s->authed) {
        int jr = jpake_response(&s->jp, m.opcode, m.cargo, m.cargo_len);
        if (jr == JP_CONTINUE)
            return send_auth(s, now) ? SESS_DROP_ERROR : SESS_RUN;
        if (jr == JP_OK) {
            on_authed(s, now);
            return s->full_pairing ? SESS_PAIRED : SESS_RUN;
        }
        logf_(s, jr == JP_BAD_SECRET ? "JPAKE step 4 HMAC mismatch" : "JPAKE error");
        return jr == JP_BAD_SECRET ? SESS_DROP_BAD_SECRET : SESS_DROP_ERROR;
    }
    on_status(s, &m, now);
    return SESS_RUN;
}

enum sess_result session_tick(session_t *s, int64_t now)
{
    if (s->busy) {
        if (now - s->sent_ms < (s->authed ? REQ_TIMEOUT_MS : AUTH_TIMEOUT_MS))
            return SESS_RUN;
        if (s->authed && s->inflight == REQ_IOB && s->tries >= 2) {
            s->busy = false; /* IOB is extra: a pump that never answers it must not cost the reading */
            s->disabled[REQ_IOB] = true;
            logf_(s, "IOB unanswered: not asked again");
            return SESS_RUN;
        }
        if (!s->authed || s->tries >= 2) {
            logf_(s, s->authed ? "status request timeout" : "auth step timeout");
            return SESS_DROP_TIMEOUT;
        }
        s->tries++; /* one retry, new txId */
        return send_req(s, s->inflight, NULL, 0, now) ? SESS_DROP_ERROR : SESS_RUN;
    }
    if (!s->authed)
        return SESS_RUN;
    if (now >= s->next_egv_ms) { /* safety net: a missed event must never freeze the display */
        s->pending |= 1u << REQ_EGV | 1u << REQ_HOME_SCREEN | 1u << REQ_IOB;
        s->next_egv_ms = now + EGV_POLL_MS;
    }
    if (now >= s->next_tsr_ms) {
        s->pending |= 1u << REQ_TIME_SINCE_RESET;
        s->next_tsr_ms = now + TSR_POLL_MS;
    }
    if (now < s->paused_until_ms || now - s->last_send_ms < MIN_GAP_MS)
        return SESS_RUN;
    for (size_t i = 0; i < sizeof PRIORITY / sizeof PRIORITY[0]; i++) {
        enum req r = PRIORITY[i];
        if (!(s->pending & 1u << r))
            continue;
        s->pending &= ~(1u << r);
        if (s->disabled[r])
            continue;
        s->tries = 1;
        return send_req(s, r, NULL, 0, now) ? SESS_DROP_ERROR : SESS_RUN;
    }
    return SESS_RUN;
}
