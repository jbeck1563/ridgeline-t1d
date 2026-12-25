/* A simulated pump for host tests: the server side of EC-JPAKE on mbedTLS, plus
 * canned status responses. Accepts the reader's packets, queues notifications. */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#include "mbedtls/ecjpake.h"
#include "proto.h"

typedef struct {
    enum chr chr;
    uint8_t d[185];
    size_t n;
} notif_t;

typedef struct {
    mbedtls_ecjpake_context srv;
    char code[7];
    uint8_t secret[32];
    bool have_secret, authed;
    reasm_t rq[CHR_COUNT];
    uint8_t cli_r1[340];
    size_t cli_r1_len;
    uint8_t srv_r1[340];
    size_t srv_r1_len;
    uint8_t nonce3[8];
    notif_t out[64];
    int nout;
    int pad_mode;      /* 0: short round framed short; 1: zero-padded to nominal */
    int short_rounds;  /* server rounds that came out short (for the log) */
    bool err9_on_bad;  /* answer a bad step-4 digest with ErrorResponse 9 */
    bool silent;       /* drop every request (out of range / drop_response) */
    uint32_t err_opcode; /* answer this CURRENT_STATUS opcode with ErrorResponse err_code (0 = none) */
    uint8_t err_code;    /* 0 means 6 (bad opcode) */
    uint32_t clock;    /* pump clock (s since 2008) */
    uint16_t mgdl;
    uint32_t reading_time;
    uint8_t arrow;     /* HomeScreenMirror trend icon, 0 means 4 (flat) */
    uint32_t iob_mudaliar, iob_swan; /* ControlIQIOB, milliunits; type 1 (Swan 6 h) */
    bool iob_silent;   /* never answer ControlIQIOB */
    int requests[256]; /* CURRENT_STATUS request count per opcode */
    int writes_control; /* writes to any non-allowlisted characteristic: must stay 0 */
    int qe_clears;
} fake_pump_t;

/* code: 6 ASCII digits the pump shows; secret: what it stored at the last pairing (or NULL). */
void pump_init(fake_pump_t *p, const char *code, const uint8_t *secret);
void pump_free(fake_pump_t *p);
void pump_write(fake_pump_t *p, enum chr chr, const uint8_t *pkt, size_t n);
void pump_event(fake_pump_t *p, uint32_t qe_bits);
