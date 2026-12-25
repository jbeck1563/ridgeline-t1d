#include "fake_pump.h"

#include <string.h>

#include "jpake.h"

int host_rng(void *ctx, unsigned char *out, size_t len); /* test_core.c */

static void notify(fake_pump_t *p, enum chr chr, uint8_t opcode, uint8_t txid, const uint8_t *cargo, size_t len)
{
    notif_t *n = &p->out[p->nout++];
    n->chr = chr;
    n->d[0] = 0; /* the pump answers in one notification (MTU 185) */
    n->d[1] = txid;
    n->d[2] = opcode;
    n->d[3] = txid;
    n->d[4] = (uint8_t)len;
    memcpy(n->d + 5, cargo, len);
    uint16_t c = crc16(n->d + 2, 3 + len);
    n->d[5 + len] = (uint8_t)c;
    n->d[6 + len] = (uint8_t)(c >> 8);
    n->n = 7 + len;
}

void pump_init(fake_pump_t *p, const char *code, const uint8_t *secret)
{
    memset(p, 0, sizeof *p);
    memcpy(p->code, code, 6);
    if (secret) {
        memcpy(p->secret, secret, 32);
        p->have_secret = true;
    }
    for (int i = 0; i < CHR_COUNT; i++)
        reasm_reset(&p->rq[i]);
    mbedtls_ecjpake_init(&p->srv);
    mbedtls_ecjpake_setup(&p->srv, MBEDTLS_ECJPAKE_SERVER, MBEDTLS_MD_SHA256, MBEDTLS_ECP_DP_SECP256R1,
                          (const unsigned char *)code, 6);
    p->clock = 600000000;
    p->reading_time = p->clock - 60;
    p->mgdl = 123;
}

void pump_free(fake_pump_t *p) { mbedtls_ecjpake_free(&p->srv); }

void pump_event(fake_pump_t *p, uint32_t qe)
{
    notif_t *n = &p->out[p->nout++];
    n->chr = CHR_QUALIFYING_EVENTS;
    for (int i = 0; i < 4; i++)
        n->d[i] = (uint8_t)(qe >> (8 * i));
    n->n = 4;
}

/* Server round as the pump would frame it: short when mbedTLS wrote a short scalar,
 * or zero-padded to the nominal length (report 2.6 point 2: both are handled). */
static size_t framed(fake_pump_t *p, size_t real, size_t nominal)
{
    if (real != nominal)
        p->short_rounds++;
    return p->pad_mode ? nominal : real;
}

static void auth(fake_pump_t *p, const msg_t *m)
{
    uint8_t c[200] = {0};
    size_t olen;
    switch (m->opcode) {
    case 0x20: /* 1a */
        memcpy(p->cli_r1, m->cargo + 2, 165);
        p->cli_r1_len = 165;
        mbedtls_ecjpake_write_round_one(&p->srv, p->srv_r1, sizeof p->srv_r1, &p->srv_r1_len, host_rng, NULL);
        memcpy(c + 2, p->srv_r1, 165);
        notify(p, CHR_AUTHORIZATION, 0x21, m->txid, c, 167);
        break;
    case 0x22: { /* 1b */
        memcpy(p->cli_r1 + 165, m->cargo + 2, 165);
        if (mbedtls_ecjpake_read_round_one(&p->srv, p->cli_r1, 330))
            return; /* a real pump would not answer a bad round */
        size_t rest = p->srv_r1_len - 165;
        memcpy(c + 2, p->srv_r1 + 165, rest);
        notify(p, CHR_AUTHORIZATION, 0x23, m->txid, c, 2 + framed(p, p->srv_r1_len, 330) - 165);
        break;
    }
    case 0x24: /* 2 */
        if (mbedtls_ecjpake_read_round_two(&p->srv, m->cargo + 2, 165))
            return;
        mbedtls_ecjpake_write_round_two(&p->srv, c + 2, sizeof c - 2, &olen, host_rng, NULL);
        size_t slen;
        mbedtls_ecjpake_derive_secret(&p->srv, p->secret, 32, &slen, host_rng, NULL);
        p->have_secret = true;
        notify(p, CHR_AUTHORIZATION, 0x25, m->txid, c, 2 + framed(p, olen, 168));
        break;
    case 0x26: /* 3 */
        if (!p->have_secret)
            return;
        host_rng(NULL, p->nonce3, 8);
        memcpy(c + 2, p->nonce3, 8);
        notify(p, CHR_AUTHORIZATION, 0x27, m->txid, c, 18);
        break;
    case 0x28: { /* 4 */
        uint8_t key[32], want[32], n4[8];
        jpake_session_key(p->secret, p->nonce3, key);
        jpake_digest(key, m->cargo + 2, want);
        bool ok = memcmp(want, m->cargo + 18, 32) == 0;
        if (!ok && p->err9_on_bad) {
            uint8_t e[2] = {0x28, 9};
            notify(p, CHR_AUTHORIZATION, OP_ERROR_RESPONSE, m->txid, e, 2);
            return;
        }
        p->authed = ok;
        host_rng(NULL, n4, 8);
        memcpy(c + 2, n4, 8);
        jpake_digest(key, n4, c + 18);
        notify(p, CHR_AUTHORIZATION, 0x29, m->txid, c, 50);
        break;
    }
    }
}

static void status(fake_pump_t *p, const msg_t *m)
{
    uint8_t c[48] = {0};
    size_t len = 0;
    p->requests[m->opcode]++;
    if (!p->authed)
        return;
    if (m->opcode == p->err_opcode) {
        uint8_t e[2] = {m->opcode, p->err_code ? p->err_code : 6};
        notify(p, CHR_CURRENT_STATUS, OP_ERROR_RESPONSE, m->txid, e, 2);
        return;
    }
    switch (m->opcode) {
    case 0x22: /* EGV */
        memcpy(c, &p->reading_time, 4);
        c[4] = (uint8_t)p->mgdl;
        c[5] = (uint8_t)(p->mgdl >> 8);
        c[6] = 1;
        c[7] = 0xFF;
        len = 8;
        break;
    case 0x36: memcpy(c, &p->clock, 4); len = 8; break;
    case 0x38: c[0] = p->arrow ? p->arrow : 4; c[1] = 255; len = 9; break;
    case 0x50: c[0] = 2; c[9] = 3; len = 10; break;
    case 0x20: c[0] = 3; c[2] = 5; len = 4; break;
    case 0x54: c[16] = 0x39; c[17] = 0x30; len = 48; break;
    case 0x6C:
        if (p->iob_silent)
            return;
        memcpy(c, &p->iob_mudaliar, 4);
        memcpy(c + 12, &p->iob_swan, 4);
        c[4] = 0x10; /* time remaining 0x0e10 = 3600 s */
        c[5] = 0x0e;
        c[16] = 1;
        len = 17;
        break;
    default: return;
    }
    notify(p, CHR_CURRENT_STATUS, (uint8_t)(m->opcode + 1), m->txid, c, len);
}

void pump_write(fake_pump_t *p, enum chr chr, const uint8_t *pkt, size_t n)
{
    if (chr == CHR_QUALIFYING_EVENTS) {
        p->qe_clears += n == 4 && !memcmp(pkt, QE_CLEAR, 4);
        return;
    }
    if (chr != CHR_AUTHORIZATION && chr != CHR_CURRENT_STATUS) {
        p->writes_control++;
        return;
    }
    msg_t m;
    if (reasm_feed(&p->rq[chr], pkt, n, &m) != REASM_DONE || p->silent)
        return;
    if (chr == CHR_AUTHORIZATION)
        auth(p, &m);
    else
        status(p, &m);
}
