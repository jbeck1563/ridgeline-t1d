#include "proto.h"

#include <string.h>

/* Compile-time safety (report section 6): no allowlist row may target CONTROL,
 * CONTROL_STREAM or HISTORY_LOG, and the two CURRENT_STATUS requests that start
 * history streams (0x3C HistoryLog, 0x7E CreateHistoryLog) are excluded. Adding such
 * a row stops the build. */
#define X(c, op, len, name)                                                              \
    _Static_assert(CHR_##c == CHR_AUTHORIZATION || CHR_##c == CHR_CURRENT_STATUS,        \
                   #name ": requests may only target AUTHORIZATION or CURRENT_STATUS");  \
    _Static_assert(!(CHR_##c == CHR_CURRENT_STATUS && ((op) == 0x3C || (op) == 0x7E)),   \
                   #name ": history requests are not allowed");                          \
    _Static_assert((op) % 2 == 0, #name ": request opcodes are even");
REQ_ALLOWLIST(X)
#undef X

const req_info_t REQ_INFO[REQ_COUNT] = {
#define X(c, op, len, name) [REQ_##name] = {CHR_##c, (op), (len), #name},
    REQ_ALLOWLIST(X)
#undef X
};

const uint8_t QE_CLEAR[4] = {0, 0, 0, 0};

uint16_t crc16(const uint8_t *data, size_t len)
{
    uint16_t c = 0xFFFF; /* CRC-16/CCITT-FALSE */
    for (size_t i = 0; i < len; i++) {
        c ^= (uint16_t)data[i] << 8;
        for (int b = 0; b < 8; b++)
            c = (c & 0x8000) ? (uint16_t)((c << 1) ^ 0x1021) : (uint16_t)(c << 1);
    }
    return c;
}

bool req_allowed(enum chr chr, uint8_t opcode)
{
    for (int i = 0; i < REQ_COUNT; i++)
        if (REQ_INFO[i].chr == chr && REQ_INFO[i].opcode == opcode)
            return true;
    return false;
}

int req_encode(enum req req, uint8_t txid, const uint8_t *cargo, size_t cargo_len, packets_t *out)
{
    if ((unsigned)req >= REQ_COUNT)
        return -1;
    const req_info_t *ri = &REQ_INFO[req];
    if (cargo_len != ri->cargo_len || !req_allowed(ri->chr, ri->opcode))
        return -1;

    uint8_t msg[3 + 167 + 2];
    msg[0] = ri->opcode;
    msg[1] = txid;
    msg[2] = (uint8_t)cargo_len;
    if (cargo_len)
        memcpy(msg + 3, cargo, cargo_len);
    uint16_t c = crc16(msg, 3 + cargo_len);
    msg[3 + cargo_len] = (uint8_t)(c & 0xFF); /* low byte first */
    msg[4 + cargo_len] = (uint8_t)(c >> 8);
    size_t total = 5 + cargo_len;

    int n = (int)((total + 17) / 18);
    out->count = n;
    out->chr = ri->chr;
    for (int i = 0; i < n; i++) {
        size_t off = (size_t)i * 18, chunk = total - off < 18 ? total - off : 18;
        out->data[i][0] = (uint8_t)(n - 1 - i);
        out->data[i][1] = txid;
        memcpy(&out->data[i][2], msg + off, chunk);
        out->len[i] = (uint8_t)(chunk + 2);
    }
    return 0;
}

void reasm_reset(reasm_t *r)
{
    r->len = 0;
    r->active = false;
}

int reasm_feed(reasm_t *r, const uint8_t *pkt, size_t n, msg_t *out)
{
    if (n < 3) {
        reasm_reset(r);
        return REASM_ERR;
    }
    uint8_t remaining = pkt[0] & 0x0F, txid = pkt[1];
    if (!r->active || txid != r->txid) { /* new message: a stale partial buffer is dropped */
        r->len = 0;
        r->txid = txid;
        r->active = true;
    }
    size_t chunk = n - 2;
    if (r->len + chunk > sizeof r->buf) {
        reasm_reset(r);
        return REASM_ERR;
    }
    memcpy(r->buf + r->len, pkt + 2, chunk);
    r->len += chunk;
    if (remaining)
        return REASM_MORE;

    size_t len = r->len;
    reasm_reset(r);
    if (len < 5)
        return REASM_ERR;
    size_t cargo_len = r->buf[2];
    if (3 + cargo_len + 2 > len) /* a short cargo: trust the bytes that arrived */
        cargo_len = len - 5;
    size_t body = 3 + cargo_len;
    uint16_t want = (uint16_t)(r->buf[body] | (r->buf[body + 1] << 8));
    if (crc16(r->buf, body) != want)
        return REASM_ERR;
    out->opcode = r->buf[0];
    out->txid = r->buf[1];
    out->cargo_len = (uint8_t)cargo_len;
    memcpy(out->cargo, r->buf + 3, cargo_len);
    return REASM_DONE;
}

static uint32_t u32le(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static uint16_t u16le(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }

bool parse_egv(const msg_t *m, egv_t *o)
{
    if (m->opcode != 0x23 || m->cargo_len < 8)
        return false;
    o->reading_time = u32le(m->cargo);
    o->mgdl = u16le(m->cargo + 4);
    o->status = m->cargo[6];
    o->trend_rate = (int8_t)m->cargo[7];
    return true;
}

bool parse_tsr(const msg_t *m, tsr_t *o)
{
    if (m->opcode != 0x37 || m->cargo_len < 4)
        return false;
    o->pump_time = u32le(m->cargo);
    o->since_reset = m->cargo_len >= 8 ? u32le(m->cargo + 4) : 0;
    return true;
}

bool parse_hsm(const msg_t *m, hsm_t *o)
{
    if (m->opcode != 0x39 || m->cargo_len < 2)
        return false;
    o->trend_icon = m->cargo[0];
    o->alert_icon = m->cargo[1];
    return true;
}

bool parse_cgm_status(const msg_t *m, cgm_status_t *o)
{
    if (m->opcode != 0x51 || m->cargo_len < 1)
        return false;
    o->session_state = m->cargo[0];
    o->tx_battery = m->cargo_len >= 10 ? m->cargo[9] : 0;
    return true;
}

bool parse_api_version(const msg_t *m, api_version_t *o)
{
    if (m->opcode != 0x21 || m->cargo_len < 4)
        return false;
    o->major = u16le(m->cargo);
    o->minor = u16le(m->cargo + 2);
    return true;
}

bool parse_pump_version(const msg_t *m, pump_version_t *o)
{
    if (m->opcode != 0x55 || m->cargo_len < 20)
        return false;
    o->serial = u32le(m->cargo + 16);
    return true;
}

bool parse_iob(const msg_t *m, iob_t *o)
{
    if (m->opcode != 0x6D || m->cargo_len < 17)
        return false;
    uint32_t mudaliar = u32le(m->cargo), swan = u32le(m->cargo + 12);
    o->type = m->cargo[16];
    /* PumpX2's getPumpDisplayedIOB: an unknown type falls back to the larger value */
    o->milliunits = o->type == 0 ? mudaliar : o->type == 1 ? swan : mudaliar > swan ? mudaliar : swan;
    o->remaining_s = u32le(m->cargo + 4);
    return true;
}

bool parse_error(const msg_t *m, error_resp_t *o)
{
    if (m->opcode != OP_ERROR_RESPONSE || m->cargo_len < 2)
        return false;
    o->request_opcode = m->cargo[0];
    o->error_code = m->cargo[1];
    return true;
}
