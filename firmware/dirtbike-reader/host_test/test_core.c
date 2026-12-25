/* Host tests for the portable core: report sections 1.1, 2.6, 2.8, 6, 7.2, 7.3.
 * Usage: test_core [screens-dir]   (screens-dir: write PBM renders of every screen state)
 *        test_core --frame <txid> <opcode-hex> <cargo-hex>   (used by tools/crosscheck.py)
 *        test_core --hkdf <salt-hex> <ikm-hex>
 *        test_core --client <code>|- [secret-hex]   (line protocol for tools/jpake_interop.py:
 *            prints "W <packets hex>" per request, reads "N <packet hex>" notifications,
 *            ends with "OK <derived secret hex>" or "FAIL <reason>")
 *        test_core jpake-server <code> | jpake-server-resume <code> <secret-hex>
 *            (the fake pump behind cliparser's line format, to self-test the interop driver) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "battlog.h"
#include "fake_pump.h"
#include "jpake.h"
#include "policy.h"
#include "proto.h"
#include "ridelog.h"
#include "pumpx2_data.h"
#include "render.h"
#include "session.h"
#include "stats.h"
#include "view.h"

static int fails, checks;
#define CHECK(c)                                                              \
    do {                                                                      \
        checks++;                                                             \
        if (!(c)) {                                                           \
            fails++;                                                          \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);      \
        }                                                                     \
    } while (0)

static uint64_t rng_state = 0x9E3779B97F4A7C15ull;
int host_rng(void *ctx, unsigned char *out, size_t len)
{
    (void)ctx;
    for (size_t i = 0; i < len; i++) { /* splitmix64: deterministic, test-only */
        uint64_t z = (rng_state += 0x9E3779B97F4A7C15ull);
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
        out[i] = (unsigned char)(z ^ (z >> 31));
    }
    return 0;
}

static size_t unhex(const char *h, uint8_t *out)
{
    size_t n = strlen(h) / 2;
    for (size_t i = 0; i < n; i++)
        sscanf(h + 2 * i, "%2hhx", &out[i]);
    return n;
}

static void tohex(const uint8_t *b, size_t n, char *out)
{
    for (size_t i = 0; i < n; i++)
        sprintf(out + 2 * i, "%02x", b[i]);
}

/* Reassemble a capture (array of packet hex strings) into one message. */
static int capture_msg(const char *const *cap, msg_t *m)
{
    reasm_t r;
    reasm_reset(&r);
    int ret = REASM_ERR;
    for (int i = 0; cap[i]; i++) {
        uint8_t pkt[200];
        size_t n = unhex(cap[i], pkt);
        ret = reasm_feed(&r, pkt, n, m);
    }
    return ret;
}

/* ---- 1.1 framing vectors ------------------------------------------------------------- */
static void test_framing(void)
{
    packets_t p;
    char hex[64];
    CHECK(req_encode(REQ_EGV, 3, NULL, 0, &p) == 0 && p.count == 1);
    tohex(p.data[0], p.len[0], hex);
    CHECK(strcmp(hex, "00032203006971") == 0);

    static const char *const egv[] = {"0032233208c87c131c7b0001ff5eb5", "004c234c08f27d131c7a0001ff5e4a",
                                      "000323030800000000000004007b52"};
    for (int i = 0; i < 3; i++) {
        const char *cap[] = {egv[i], NULL};
        msg_t m;
        egv_t e;
        CHECK(capture_msg(cap, &m) == REASM_DONE);
        CHECK(parse_egv(&m, &e));
        if (i == 0)
            CHECK(e.reading_time == 471039176 && e.mgdl == 123 && e.status == EGV_VALID && e.trend_rate == -1);
        if (i == 2)
            CHECK(e.status == EGV_UNAVAILABLE);
    }
    { /* a flipped byte must fail the CRC */
        const char *cap[] = {"0032233208c87c131c7b0001fe5eb5", NULL};
        msg_t m;
        CHECK(capture_msg(cap, &m) == REASM_ERR);
    }

    /* Official-app JPAKE requests: reassemble, re-encode with our encoder, compare every packet. */
    static const struct { const char *const *cap; enum req req; } reqs[] = {
        {CAP_JPAKE1A_REQ, REQ_JPAKE1A}, {CAP_JPAKE1B_REQ, REQ_JPAKE1B}, {CAP_JPAKE2_REQ, REQ_JPAKE2},
        {CAP_JPAKE3_REQ, REQ_JPAKE3},   {CAP_JPAKE4_REQ, REQ_JPAKE4},
    };
    for (size_t i = 0; i < sizeof reqs / sizeof reqs[0]; i++) {
        msg_t m;
        CHECK(capture_msg(reqs[i].cap, &m) == REASM_DONE);
        CHECK(m.opcode == REQ_INFO[reqs[i].req].opcode && m.cargo_len == REQ_INFO[reqs[i].req].cargo_len);
        CHECK(req_encode(reqs[i].req, m.txid, m.cargo, m.cargo_len, &p) == 0);
        int n = 0;
        while (reqs[i].cap[n])
            n++;
        CHECK(p.count == n);
        for (int k = 0; k < n && k < p.count; k++) {
            char h[64];
            tohex(p.data[k], p.len[k], h);
            CHECK(strcmp(h, reqs[i].cap[k]) == 0);
        }
    }
    /* Responses from the real pump parse, and the server round walks to its nominal length. */
    msg_t a, b, r2;
    CHECK(capture_msg(CAP_JPAKE1A_RESP, &a) == REASM_DONE && a.opcode == 0x21 && a.cargo_len == 167);
    CHECK(capture_msg(CAP_JPAKE1B_RESP, &b) == REASM_DONE && b.opcode == 0x23 && b.cargo_len == 167);
    CHECK(capture_msg(CAP_JPAKE2_RESP, &r2) == REASM_DONE && r2.opcode == 0x25 && r2.cargo_len == 170);
    CHECK(jpake_walk(r2.cargo + 5, 165, 1) == 165);

    /* Reassembly is keyed by txId: a new txId drops a stale partial message (PumpX2 #128). */
    reasm_t r;
    reasm_reset(&r);
    msg_t m;
    uint8_t part[] = {0x01, 0x07, 0x22, 0x07, 0x00};
    CHECK(reasm_feed(&r, part, sizeof part, &m) == REASM_MORE);
    uint8_t whole[20];
    size_t n = unhex("0032233208c87c131c7b0001ff5eb5", whole);
    CHECK(reasm_feed(&r, whole, n, &m) == REASM_DONE && m.txid == 0x32);
}

/* ---- section 6 safety ------------------------------------------------------------------ */
static const char *const DENYLIST[] = { /* report section 6, by PumpX2 class name */
    "AdditionalBolusRequest", "CreateIDPRequest", "DeleteIDPRequest", "EnterChangeCartridgeModeRequest",
    "EnterFillTubingModeRequest", "FillCannulaRequest", "InitiateBolusRequest", "RenameIDPRequest",
    "ResumePumpingRequest", "SetActiveIDPRequest", "SetModesRequest", "SetTempRateRequest", "StopTempRateRequest",
    "SuspendPumpingRequest", "BolusPermissionRequest", "BolusPermissionReleaseRequest", "CancelBolusRequest",
    "RemoteCarbEntryRequest", "RemoteBgEntryRequest", "ChangeControlIQSettingsRequest", "SetMaxBasalLimitRequest",
    "SetMaxBolusLimitRequest", "SetIDPSegmentRequest", "SetIDPSettingsRequest", "SetQuickBolusSettingsRequest",
    "SetSleepScheduleRequest", "CgmHighLowAlertRequest", "CgmOutOfRangeAlertRequest", "CgmRiseFallAlertRequest",
    "SetLowInsulinAlertRequest", "SetAutoOffAlertRequest", "SetPumpAlertSnoozeRequest",
    "DismissNotificationRequest", "ChangeTimeDateRequest", "SetSensorTypeRequest", "SetG6TransmitterIdRequest",
    "SetDexcomG7PairingCodeRequest", "StartDexcomG6SensorSessionRequest", "StopDexcomCGMSensorSessionRequest",
    "PrimeTubingSuspendRequest", "ExitChangeCartridgeModeRequest", "ExitFillTubingModeRequest",
    "DisconnectPumpRequest", "ActivateShelfModeRequest", "FactoryResetRequest", "FactoryResetBRequest",
    "SetPumpSoundsRequest", "PlaySoundRequest", "SetBgReminderRequest", "SetSiteChangeReminderRequest",
    "SetMissedMealBolusReminderRequest", "UserInteractionRequest", "SetConfigurableFeatureRequest",
    "SetRuntimeConfigRequest", "SendTipsControlGenericTestRequest", "JoinFSL3Request",
    "StreamDataPreflightRequest", "CreateHistoryLogRequest", "HistoryLogRequest",
};
static const char *const PX_NAME[REQ_COUNT] = {
    [REQ_JPAKE1A] = "Jpake1aRequest", [REQ_JPAKE1B] = "Jpake1bRequest", [REQ_JPAKE2] = "Jpake2Request",
    [REQ_JPAKE3] = "Jpake3SessionKeyRequest", [REQ_JPAKE4] = "Jpake4KeyConfirmationRequest",
    [REQ_API_VERSION] = "ApiVersionRequest", [REQ_EGV] = "CurrentEGVGuiDataRequest",
    [REQ_TIME_SINCE_RESET] = "TimeSinceResetRequest", [REQ_HOME_SCREEN] = "HomeScreenMirrorRequest",
    [REQ_CGM_STATUS] = "CGMStatusRequest", [REQ_PUMP_VERSION] = "PumpVersionRequest",
    [REQ_IOB] = "ControlIQIOBRequest",
};

static enum chr px_chr(enum px_chr c)
{
    switch (c) {
    case PX_CURRENT_STATUS: return CHR_CURRENT_STATUS;
    case PX_AUTHORIZATION: return CHR_AUTHORIZATION;
    case PX_CONTROL: return CHR_CONTROL;
    case PX_CONTROL_STREAM: return CHR_CONTROL_STREAM;
    case PX_HISTORY_LOG: return CHR_HISTORY_LOG;
    default: return CHR_QUALIFYING_EVENTS;
    }
}

static void test_safety(void)
{
    int n_px = (int)(sizeof PX_REQUESTS / sizeof PX_REQUESTS[0]), control_or_signed = 0, insulin = 0;
    /* Every PumpX2 request class: allowed iff it is one of ours, never if CONTROL, signed or insulin. */
    for (int i = 0; i < n_px; i++) {
        const px_request_t *x = &PX_REQUESTS[i];
        enum chr c = px_chr(x->chr);
        bool ours = false;
        for (int r = 0; r < REQ_COUNT; r++)
            ours |= strcmp(PX_NAME[r], x->name) == 0;
        CHECK(req_allowed(c, x->opcode) == ours);
        if (x->chr == PX_CONTROL || x->chr == PX_CONTROL_STREAM || x->is_signed) {
            control_or_signed++;
            CHECK(!req_allowed(c, x->opcode));
        }
        if (x->modifies_insulin) {
            insulin++;
            CHECK(!req_allowed(c, x->opcode));
        }
    }
    CHECK(control_or_signed == 69); /* report section 6: 65 on CONTROL or signed at 6c3f824c; 79360d46 adds 4 */
    CHECK(insulin == 14);
    /* Every named denylist entry exists in PumpX2 and is rejected. */
    for (size_t d = 0; d < sizeof DENYLIST / sizeof DENYLIST[0]; d++) {
        int found = 0;
        for (int i = 0; i < n_px; i++)
            if (!strcmp(PX_REQUESTS[i].name, DENYLIST[d])) {
                found = 1;
                CHECK(!req_allowed(px_chr(PX_REQUESTS[i].chr), PX_REQUESTS[i].opcode));
            }
        if (!found)
            fprintf(stderr, "denylist name not in PumpX2: %s\n", DENYLIST[d]);
        CHECK(found);
    }
    /* Each allowlist row matches PumpX2's class: same characteristic and opcode, unsigned. */
    for (int r = 0; r < REQ_COUNT; r++) {
        int ok = 0;
        for (int i = 0; i < n_px; i++)
            if (!strcmp(PX_REQUESTS[i].name, PX_NAME[r]))
                ok = px_chr(PX_REQUESTS[i].chr) == REQ_INFO[r].chr && PX_REQUESTS[i].opcode == REQ_INFO[r].opcode &&
                     !PX_REQUESTS[i].is_signed;
        CHECK(ok);
    }
    /* Exhaustive: no opcode at all on CONTROL, CONTROL_STREAM, HISTORY_LOG or QUALIFYING_EVENTS. */
    for (int c = 0; c < CHR_COUNT; c++)
        for (int op = 0; op < 256; op++)
            if (c != CHR_AUTHORIZATION && c != CHR_CURRENT_STATUS)
                CHECK(!req_allowed((enum chr)c, (uint8_t)op));
    /* The encoder refuses anything outside the table or with the wrong cargo size. */
    packets_t p;
    uint8_t cargo[167] = {0};
    CHECK(req_encode(REQ_COUNT, 0, NULL, 0, &p) == -1);
    CHECK(req_encode((enum req)-1, 0, NULL, 0, &p) == -1);
    CHECK(req_encode(REQ_EGV, 0, cargo, 1, &p) == -1);
    CHECK(req_encode(REQ_JPAKE1A, 0, cargo, 166, &p) == -1);
    for (int r = 0; r < REQ_COUNT; r++) {
        CHECK(req_encode((enum req)r, 0, cargo, REQ_INFO[r].cargo_len, &p) == 0);
        CHECK(p.chr == CHR_AUTHORIZATION || p.chr == CHR_CURRENT_STATUS);
    }
}

/* ---- JPAKE interop vectors --------------------------------------------------------------- */
static int read_r1(mbedtls_ecjpake_context *ctx, const char *const *a, const char *const *b, bool req)
{
    msg_t ma, mb;
    uint8_t r1[340];
    if (capture_msg(a, &ma) != REASM_DONE || capture_msg(b, &mb) != REASM_DONE)
        return -1;
    (void)req;
    memcpy(r1, ma.cargo + 2, ma.cargo_len - 2u);
    memcpy(r1 + ma.cargo_len - 2, mb.cargo + 2, mb.cargo_len - 2u);
    int w = jpake_walk(r1, ma.cargo_len + mb.cargo_len - 4u, 2);
    return w == 330 ? mbedtls_ecjpake_read_round_one(ctx, r1, (size_t)w) : -2;
}

static void setup_ctx(mbedtls_ecjpake_context *c, mbedtls_ecjpake_role role)
{
    mbedtls_ecjpake_init(c);
    mbedtls_ecjpake_setup(c, role, MBEDTLS_MD_SHA256, MBEDTLS_ECP_DP_SECP256R1, (const unsigned char *)"123456", 6);
}

static void test_jpake_vectors(void)
{
    mbedtls_ecjpake_context cli, srv, tmp;
    /* Real pump's round 1 verifies with mbedTLS as client (ZKP hash, ids, encoding). */
    setup_ctx(&cli, MBEDTLS_ECJPAKE_CLIENT);
    CHECK(read_r1(&cli, CAP_JPAKE1A_RESP, CAP_JPAKE1B_RESP, false) == 0);
    mbedtls_ecjpake_free(&cli);
    /* Official app's round 1 verifies with mbedTLS as server. */
    setup_ctx(&srv, MBEDTLS_ECJPAKE_SERVER);
    CHECK(read_r1(&srv, CAP_JPAKE1A_REQ, CAP_JPAKE1B_REQ, true) == 0);
    mbedtls_ecjpake_free(&srv);

    /* PumpX2's simulated session (Java EcJpake): rounds 1 and 2 in both directions. */
    uint8_t c1[330], s1[330], c2[165], s2[168], b[340];
    unhex(SIM_CLI_ROUND1, c1);
    unhex(SIM_SRV_ROUND1, s1);
    unhex(SIM_CLI_ROUND2, c2);
    unhex(SIM_SRV_ROUND2, s2);
    setup_ctx(&srv, MBEDTLS_ECJPAKE_SERVER);
    setup_ctx(&cli, MBEDTLS_ECJPAKE_CLIENT);
    CHECK(mbedtls_ecjpake_read_round_one(&srv, c1, 330) == 0); /* srv.Xp1/Xp2 = client points */
    CHECK(mbedtls_ecjpake_read_round_one(&cli, s1, 330) == 0); /* cli.Xp1/Xp2 = server points */
    /* Round 2 checks need the peer's view of "my" points: copy the public points across. */
    setup_ctx(&tmp, MBEDTLS_ECJPAKE_SERVER);
    mbedtls_ecp_copy(&tmp.MBEDTLS_PRIVATE(Xp1), &srv.MBEDTLS_PRIVATE(Xp1));
    mbedtls_ecp_copy(&tmp.MBEDTLS_PRIVATE(Xp2), &srv.MBEDTLS_PRIVATE(Xp2));
    mbedtls_ecp_copy(&tmp.MBEDTLS_PRIVATE(Xm1), &cli.MBEDTLS_PRIVATE(Xp1));
    mbedtls_ecp_copy(&tmp.MBEDTLS_PRIVATE(Xm2), &cli.MBEDTLS_PRIVATE(Xp2));
    CHECK(mbedtls_ecjpake_read_round_two(&tmp, c2, 165) == 0); /* Java client's round 2 */
    mbedtls_ecjpake_free(&tmp);
    setup_ctx(&tmp, MBEDTLS_ECJPAKE_CLIENT);
    mbedtls_ecp_copy(&tmp.MBEDTLS_PRIVATE(Xp1), &cli.MBEDTLS_PRIVATE(Xp1));
    mbedtls_ecp_copy(&tmp.MBEDTLS_PRIVATE(Xp2), &cli.MBEDTLS_PRIVATE(Xp2));
    mbedtls_ecp_copy(&tmp.MBEDTLS_PRIVATE(Xm1), &srv.MBEDTLS_PRIVATE(Xp1));
    mbedtls_ecp_copy(&tmp.MBEDTLS_PRIVATE(Xm2), &srv.MBEDTLS_PRIVATE(Xp2));
    CHECK(mbedtls_ecjpake_read_round_two(&tmp, s2, 168) == 0); /* Java server's round 2 */
    memcpy(b, s2, 168); /* a tampered round must fail cleanly */
    b[100] ^= 1;
    CHECK(mbedtls_ecjpake_read_round_two(&tmp, b, 168) != 0);
    mbedtls_ecjpake_free(&tmp);
    mbedtls_ecjpake_free(&cli);
    mbedtls_ecjpake_free(&srv);

    /* Session key and server digest: HKDF(serverNonce3, derivedSecret), HMAC(key, serverNonce4). */
    uint8_t secret[32], n3[8], n4[8], key[32], dig[32], want[32];
    unhex(SIM_SECRET, secret);
    unhex("e734344901549417", n3);
    unhex("ad08275f109e41b0", n4);
    unhex(SIM_SRV_DIGEST, want);
    CHECK(jpake_session_key(secret, n3, key) == 0 && jpake_digest(key, n4, dig) == 0);
    CHECK(memcmp(dig, want, 32) == 0);

    /* Length walk: a short scalar framed short or zero-padded walks to the real length. */
    uint8_t kkp[200] = {0};
    kkp[0] = 65;
    kkp[66] = 65;
    kkp[132] = 31; /* r one byte short */
    CHECK(jpake_walk(kkp, 164, 1) == 164);
    CHECK(jpake_walk(kkp, 165, 1) == 164);
    CHECK(jpake_walk(kkp, 160, 1) == -1);
}

/* ---- handshakes against the fake pump --------------------------------------------------- */
typedef struct {
    fake_pump_t *pump;
    int writes;
} link_t;

static int io_write(void *u, const packets_t *p)
{
    link_t *l = u;
    CHECK(p->chr == CHR_AUTHORIZATION || p->chr == CHR_CURRENT_STATUS);
    for (int i = 0; i < p->count; i++)
        pump_write(l->pump, p->chr, p->data[i], p->len[i]);
    l->writes++;
    return 0;
}

static int io_qe(void *u)
{
    link_t *l = u;
    pump_write(l->pump, CHR_QUALIFYING_EVENTS, QE_CLEAR, 4);
    return 0;
}

static uint8_t g_secret[32]; /* the secret a run paired with */
static int g_write_retries; /* the last run's short-scalar rewrites (session_end wipes jp) */

/* Run a connection until it ends or `until_ms` passes; returns the final session result. */
static enum sess_result run(session_t *s, fake_pump_t *pump, pump_data_t *d, const char *code,
                            const uint8_t *secret, int64_t *now, int64_t until_ms, bool *paired)
{
    static link_t l;
    l = (link_t){pump, 0};
    session_io_t io = {io_write, io_qe, NULL, &l, host_rng, NULL};
    *paired = false;
    if (session_start(s, &io, d, code, secret, *now))
        return SESS_DROP_ERROR;
    enum sess_result r = SESS_RUN;
    for (; *now < until_ms; *now += 50) {
        for (int i = 0; i < pump->nout; i++) {
            r = session_notify(s, pump->out[i].chr, pump->out[i].d, pump->out[i].n, *now);
            if (r == SESS_PAIRED) {
                *paired = true;
                memcpy(g_secret, s->jp.secret, 32);
                r = SESS_RUN;
            }
            if (r != SESS_RUN)
                break;
        }
        pump->nout = 0;
        if (r == SESS_RUN)
            r = session_tick(s, *now);
        if (r != SESS_RUN)
            break;
    }
    g_write_retries = s->jp.write_retries;
    session_end(s);
    return r;
}

static void random_code(char code[7])
{
    uint8_t b[6];
    host_rng(NULL, b, 6);
    for (int i = 0; i < 6; i++)
        code[i] = (char)('0' + b[i] % 10);
    code[6] = 0;
}

static void test_handshakes(int count)
{
    static session_t s;
    static fake_pump_t pump;
    pump_data_t d;
    int ok = 0, retries = 0, short_srv = 0;
    for (int i = 0; i < count; i++) {
        char code[7];
        random_code(code);
        pump_init(&pump, code, NULL);
        pump.pad_mode = i & 1;
        memset(&d, 0, sizeof d);
        d.cgm_session = -1;
        int64_t now = 0;
        bool paired;
        /* stop as soon as auth completes: 2 s is ample for the five exchanges */
        enum sess_result r = run(&s, &pump, &d, code, NULL, &now, 2000, &paired);
        retries += g_write_retries;
        short_srv += pump.short_rounds;
        if (r == SESS_RUN && paired && pump.authed && memcmp(pump.secret, g_secret, 32) == 0)
            ok++;
        else
            fprintf(stderr, "handshake %d failed: result %d paired %d\n", i, r, paired);
        pump_free(&pump);
    }
    printf("handshakes: %d/%d ok, client short-scalar rewrites %d, short server rounds %d\n", ok, count, retries,
           short_srv);
    CHECK(ok == count);
    CHECK(count < 1000 || retries > 0); /* ~0.7 % of client rounds come out short: the rewrite path ran */
}

static void test_session(void)
{
    static session_t s;
    static fake_pump_t pump;
    pump_data_t d;
    memset(&d, 0, sizeof d);
    d.cgm_session = -1;
    int64_t now = 0;
    bool paired;
    char code[] = "123456";

    /* Full pairing, then the status schedule. */
    pump_init(&pump, code, NULL);
    pump.err_opcode = 0x38; /* HomeScreenMirror answered with ErrorResponse 6 */
    pump.iob_mudaliar = 2100;
    pump.iob_swan = 2350;
    static link_t l;
    l = (link_t){&pump, 0};
    session_io_t io = {io_write, io_qe, NULL, &l, host_rng, NULL};
    CHECK(session_start(&s, &io, &d, code, NULL, now) == 0);
    enum sess_result r = SESS_RUN;
    for (; now < 200000 && (r == SESS_RUN || r == SESS_PAIRED); now += 50) {
        if (now == 100000)
            pump_event(&pump, QE_CGM_CHANGE);
        for (int i = 0; i < pump.nout; i++) {
            r = session_notify(&s, pump.out[i].chr, pump.out[i].d, pump.out[i].n, now);
            CHECK(r == SESS_RUN || r == SESS_PAIRED);
        }
        pump.nout = 0;
        r = session_tick(&s, now);
    }
    uint8_t secret[32];
    memcpy(secret, s.jp.secret, 32);
    CHECK(r == SESS_RUN && s.authed);
    CHECK(d.have_egv && d.egv.mgdl == 123 && d.have_clock && d.clock_pump == pump.clock && d.cgm_session == 2);
    CHECK(d.have_api && d.api.major == 3 && d.api.minor == 5 && d.serial == 0x3039);
    CHECK(!d.have_hsm && s.disabled[REQ_HOME_SCREEN]); /* ErrorResponse drops that request type only */
    CHECK(pump.requests[0x38] == 1);                    /* and it is not asked again this session */
    /* 200 s: initial + polls at 60, 120, 180 s + the CGM_CHANGE event = 5 EGV requests */
    CHECK(pump.requests[0x22] == 5);
    CHECK(pump.requests[0x50] == 2 && pump.requests[0x36] == 1 && pump.requests[0x20] == 1);
    CHECK(pump.qe_clears == 1);
    CHECK(pump.writes_control == 0);
    /* IOB: the value the pump shows for its type (Swan 6 h), asked with every reading */
    CHECK(d.have_iob && d.iob.milliunits == 2350 && d.iob.type == 1 && d.iob.remaining_s == 3600);
    CHECK(pump.requests[0x6C] == 5);
    session_end(&s);
    pump_free(&pump);

    /* Reconnect with the stored secret: rounds 3 and 4 only. */
    pump_init(&pump, code, secret);
    d.have_api = true;
    r = run(&s, &pump, &d, NULL, secret, &now, now + 5000, &paired);
    CHECK(r == SESS_RUN && pump.authed && !paired);
    CHECK(pump.requests[0x20] == 0); /* ApiVersion cached */
    pump_free(&pump);

    /* A pump that never answers ControlIQIOB keeps the link and the readings: IOB is dropped. */
    pump_init(&pump, code, secret);
    pump.iob_silent = true;
    pump.mgdl = 140;
    r = run(&s, &pump, &d, NULL, secret, &now, now + 70000, &paired);
    CHECK(r == SESS_RUN && s.disabled[REQ_IOB] && pump.requests[0x6C] == 2);
    CHECK(d.egv.mgdl == 140 && pump.requests[0x22] >= 2);
    pump_free(&pump);

    /* Wrong stored secret: step 4 mismatch, the only reason to erase it. */
    uint8_t wrong[32];
    memcpy(wrong, secret, 32);
    wrong[0] ^= 1;
    pump_init(&pump, code, secret);
    r = run(&s, &pump, &d, NULL, wrong, &now, now + 5000, &paired);
    CHECK(r == SESS_DROP_BAD_SECRET);
    pump_free(&pump);
    /* Same with ErrorResponse 9. */
    pump_init(&pump, code, secret);
    pump.err9_on_bad = true;
    r = run(&s, &pump, &d, NULL, wrong, &now, now + 5000, &paired);
    CHECK(r == SESS_DROP_BAD_SECRET);
    pump_free(&pump);

    /* Wrong 6-digit code fails cleanly. */
    pump_init(&pump, "654321", NULL);
    r = run(&s, &pump, &d, "123456", NULL, &now, now + 10000, &paired);
    CHECK(r == SESS_DROP_BAD_SECRET && !paired);
    pump_free(&pump);

    /* Unanswered Jpake3 is a timeout (retry later), never a bad secret (ControlX2 9d9510678c). */
    pump_init(&pump, code, secret);
    pump.silent = true;
    int64_t t0 = now;
    r = run(&s, &pump, &d, NULL, secret, &now, now + 20000, &paired);
    CHECK(r == SESS_DROP_TIMEOUT && now - t0 >= AUTH_TIMEOUT_MS && now - t0 < AUTH_TIMEOUT_MS + 200);
    pump_free(&pump);

    /* Status request timeout: one retry, then drop. */
    pump_init(&pump, code, secret);
    l = (link_t){&pump, 0};
    CHECK(session_start(&s, &io, &d, NULL, secret, now) == 0);
    r = SESS_RUN;
    int64_t silent_at = -1;
    for (int64_t end = now + 30000; now < end && r == SESS_RUN; now += 50) {
        for (int i = 0; i < pump.nout && r == SESS_RUN; i++)
            r = session_notify(&s, pump.out[i].chr, pump.out[i].d, pump.out[i].n, now);
        pump.nout = 0;
        if (s.authed && silent_at < 0) {
            pump.silent = true;
            silent_at = now;
        }
        if (r == SESS_RUN)
            r = session_tick(&s, now);
    }
    CHECK(r == SESS_DROP_TIMEOUT && now - silent_at <= MIN_GAP_MS + 2 * REQ_TIMEOUT_MS + 100);
    session_end(&s);
    pump_free(&pump);

    /* A response to a txId we never sent: another client is on the link. */
    pump_init(&pump, code, secret);
    l = (link_t){&pump, 0};
    CHECK(session_start(&s, &io, &d, NULL, secret, now) == 0);
    pump.nout = 0;
    uint8_t foreign[] = {0x00, 0x99, 0x27, 0x99, 0x00, 0, 0};
    uint16_t c = crc16(foreign + 2, 3);
    foreign[5] = (uint8_t)c;
    foreign[6] = (uint8_t)(c >> 8);
    CHECK(session_notify(&s, CHR_AUTHORIZATION, foreign, sizeof foreign, now) == SESS_DROP_OTHER_APP);
    session_end(&s);
    pump_free(&pump);

    /* ErrorResponse 9 to a status read after login: reconnect, keep the secret. */
    pump_init(&pump, code, secret);
    pump.err_opcode = 0x22;
    pump.err_code = 9;
    r = run(&s, &pump, &d, NULL, secret, &now, now + 5000, &paired);
    CHECK(r == SESS_DROP_ERROR);
    pump_free(&pump);

    /* After 300 requests (txId wrapped) a foreign txId is still detected. */
    pump_init(&pump, code, secret);
    r = run(&s, &pump, &d, NULL, secret, &now, now + 3000, &paired);
    CHECK(r == SESS_RUN && s.authed);
    for (int i = 0; i < 300 && r == SESS_RUN; i++) {
        s.pending |= 1u << REQ_EGV;
        now += MIN_GAP_MS;
        r = session_tick(&s, now);
        for (int k = 0; k < pump.nout && r == SESS_RUN; k++)
            r = session_notify(&s, pump.out[k].chr, pump.out[k].d, pump.out[k].n, now);
        pump.nout = 0;
    }
    CHECK(r == SESS_RUN && pump.requests[0x22] > 256);
    uint8_t fx = (uint8_t)(s.txid + 5); /* 5 ahead of the next txId: last sent 251 requests ago */
    uint8_t foreign2[] = {0x00, fx, 0x23, fx, 0x00, 0, 0};
    c = crc16(foreign2 + 2, 3);
    foreign2[5] = (uint8_t)c;
    foreign2[6] = (uint8_t)(c >> 8);
    CHECK(session_notify(&s, CHR_CURRENT_STATUS, foreign2, sizeof foreign2, now) == SESS_DROP_OTHER_APP);
    session_end(&s);
    pump_free(&pump);
}

static void test_policy(void)
{
    CHECK(backoff_ms(0) == 500 && backoff_ms(1) == 1000 && backoff_ms(4) == 8000 && backoff_ms(5) == 10000 &&
          backoff_ms(1000) == 10000);
    ratelim_t r = {0};
    int64_t ten_min = 600000;
    CHECK(ratelim_take(&r, 0, 3, ten_min) && ratelim_take(&r, 1000, 3, ten_min) && ratelim_take(&r, 2000, 3, ten_min));
    CHECK(!ratelim_take(&r, 3000, 3, ten_min));
    CHECK(ratelim_count(&r, 3000, ten_min) == 3);
    CHECK(ratelim_take(&r, 600001, 3, ten_min)); /* the first attempt has aged out */

    /* Button: the press edge, then the off hold once at OFF_HOLD_MS. */
    button_t b = {0};
    CHECK(button_update(&b, true, 0, OFF_HOLD_MS) == BTN_NONE); /* down since boot (the wake press) */
    CHECK(button_update(&b, true, 5000, OFF_HOLD_MS) == BTN_NONE);
    CHECK(button_update(&b, false, 5100, OFF_HOLD_MS) == BTN_NONE);
    CHECK(button_update(&b, true, 6000, OFF_HOLD_MS) == BTN_PRESS);
    CHECK(button_update(&b, true, 6000 + OFF_HOLD_MS - 1, OFF_HOLD_MS) == BTN_NONE);
    CHECK(button_update(&b, false, 6000 + OFF_HOLD_MS - 1, OFF_HOLD_MS) == BTN_NONE); /* short press */
    CHECK(button_update(&b, true, 20000, OFF_HOLD_MS) == BTN_PRESS);
    CHECK(button_update(&b, true, 21000, OFF_HOLD_MS) == BTN_NONE);
    CHECK(button_update(&b, true, 20000 + OFF_HOLD_MS, OFF_HOLD_MS) == BTN_HOLD);
    CHECK(button_update(&b, true, 30000, OFF_HOLD_MS) == BTN_NONE); /* once per hold */
    CHECK(OFF_HOLD_MS == 3000);

    /* Off needs two holds with a release between, within OFF_CONFIRM_MS (moonshot W17). */
    offreq_t o = {0};
    button_t ob = {0};
    CHECK(button_update(&ob, false, 0, OFF_HOLD_MS) == BTN_NONE);
    CHECK(!off_confirm(&o, button_update(&ob, true, 1000, OFF_HOLD_MS), 1000));
    CHECK(!off_confirm(&o, button_update(&ob, true, 1000 + OFF_HOLD_MS, OFF_HOLD_MS), 1000 + OFF_HOLD_MS));
    CHECK(off_armed(&o, 1000 + OFF_HOLD_MS));
    for (int64_t t = 1000 + OFF_HOLD_MS; t < 60000; t += 100) /* held on: a strap or a crash */
        CHECK(!off_confirm(&o, button_update(&ob, true, t, OFF_HOLD_MS), t));
    CHECK(!off_armed(&o, 60000));
    CHECK(!off_confirm(&o, button_update(&ob, false, 60000, OFF_HOLD_MS), 60000));
    CHECK(!off_confirm(&o, button_update(&ob, true, 61000, OFF_HOLD_MS), 61000));
    CHECK(!off_confirm(&o, button_update(&ob, true, 61000 + OFF_HOLD_MS, OFF_HOLD_MS), 61000 + OFF_HOLD_MS));
    int64_t t2 = 61000 + OFF_HOLD_MS;
    CHECK(!off_confirm(&o, button_update(&ob, false, t2 + 500, OFF_HOLD_MS), t2 + 500));
    CHECK(!off_confirm(&o, button_update(&ob, true, t2 + 1000, OFF_HOLD_MS), t2 + 1000));
    CHECK(off_confirm(&o, button_update(&ob, true, t2 + 1000 + OFF_HOLD_MS, OFF_HOLD_MS), t2 + 1000 + OFF_HOLD_MS));
    o = (offreq_t){0}; /* the second hold too late: it only arms again */
    CHECK(!off_confirm(&o, BTN_HOLD, 0));
    CHECK(!off_confirm(&o, BTN_HOLD, OFF_CONFIRM_MS));
    CHECK(off_armed(&o, OFF_CONFIRM_MS) && off_confirm(&o, BTN_HOLD, OFF_CONFIRM_MS + 1));

    /* Low battery: three low minutes in a row, colder cells get 100 mV (moonshot W5, G3). */
    batt_t bt = {0};
    CHECK(batt_update(&bt, 3900, 20) == BATT_OK);
    CHECK(batt_update(&bt, 3300, 20) == BATT_OK); /* one sag: not a stop */
    CHECK(batt_update(&bt, 3900, 20) == BATT_OK && bt.below == 0);
    bt = (batt_t){0};
    CHECK(batt_update(&bt, 3440, 20) == BATT_WARN && batt_update(&bt, 3440, 20) == BATT_WARN);
    CHECK(batt_update(&bt, -1, 20) == BATT_WARN); /* ADC failure: no change */
    CHECK(batt_update(&bt, 3440, 20) == BATT_STOP);
    bt = (batt_t){0};
    for (int i = 0; i < 10; i++)
        CHECK(batt_update(&bt, 3400, -5) == BATT_WARN); /* cold: stop at 3.35 V */
    CHECK(batt_update(&bt, 3340, -5) == BATT_WARN && batt_update(&bt, 3340, -5) == BATT_WARN &&
          batt_update(&bt, 3340, -5) == BATT_STOP);
    bt = (batt_t){0};
    CHECK(batt_update(&bt, 3449, 0) == BATT_WARN && batt_update(&bt, 3449, 0) == BATT_WARN &&
          batt_update(&bt, 3449, 0) == BATT_STOP); /* 0 C is not cold */
    bt = (batt_t){0};
    CHECK(batt_update(&bt, 3650, 20) == BATT_OK && batt_update(&bt, 3400, 20) == BATT_WARN); /* averaged */

    /* Hold-up: five absent polls in a row (0.5 s) is a power loss; a glitch is ridden through. */
    holdup_t h = {0};
    for (int i = 0; i < 4; i++)
        CHECK(!holdup_update(&h, false));
    CHECK(!holdup_update(&h, true));
    for (int i = 0; i < 4; i++)
        CHECK(!holdup_update(&h, false));
    CHECK(holdup_update(&h, false) && holdup_update(&h, false));
    CHECK(!holdup_update(&h, true));

    /* Rev B charge window: TS volts to deg C (10k beta 3380 NTC on 38 uA), then 5..45 C with 3 C hysteresis. */
    int tc = 99;
    CHECK(ntc_temp_c(380, &tc) && tc == 25);  /* 10k */
    CHECK(ntc_temp_c(1071, &tc) && tc == 0);  /* 28.2k */
    CHECK(ntc_temp_c(186, &tc) && tc == 45);  /* 4.9k */
    CHECK(!ntc_temp_c(0, &tc) && !ntc_temp_c(59, &tc) && !ntc_temp_c(1501, &tc)); /* no adapter, open */
    CHECK(charge_allowed(true, 5) && !charge_allowed(true, 4) && charge_allowed(true, 45) && !charge_allowed(true, 46));
    CHECK(!charge_allowed(false, 7) && charge_allowed(false, 8) && charge_allowed(false, 42) && !charge_allowed(false, 43));

    CHECK(!secret_should_erase(1) && !secret_should_erase(2) && secret_should_erase(3));

    CHECK(batt_percent(4300) == 100 && batt_percent(4200) == 100 && batt_percent(4150) == 95 &&
          batt_percent(3800) == 48 && batt_percent(VBAT_LOW_MV) == 0 && batt_percent(3000) == 0 &&
          batt_percent(-1) == 0);

    /* Auto-off: 3 hours without a pump link, from boot or the last drop. */
    int64_t t0 = 5000000, three_h = 3LL * 3600 * 1000;
    CHECK(AUTO_OFF_MS == three_h);
    CHECK(!auto_off_due(false, t0, t0 + three_h - 1));
    CHECK(auto_off_due(false, t0, t0 + three_h));
    CHECK(!auto_off_due(true, t0, t0 + 2 * three_h)); /* link up: never */
}

/* ---- staleness table (report 7.2) with a fake clock --------------------------------------- */
/* The pump advertises (heard every 2 s) and every connection attempt fails, from t0 for dur ms:
 * the time of the first watchdog action after t0, or -1. */
static int64_t wd_failing(linkwd_t *w, int64_t t0, int64_t dur, enum linkwd_act want)
{
    for (int64_t t = t0; t < t0 + dur; t += 2000) {
        linkwd_scan(w, t);
        linkwd_heard(w, t + 500);
        if (linkwd_check(w, t + 500) == want)
            return t + 500 - t0;
        linkwd_lost(w, t + 1000);
        if (linkwd_check(w, t + 1000) == want)
            return t + 1000 - t0;
    }
    return -1;
}

static void test_linkwd(void)
{
    const int64_t min = 60000, t0 = 1000000;
    /* Out of range for 9 min to 8 h: the first advert connects, no reset and no restart. */
    static const int away_min[] = {1, 9, 11, 29, 31, 50, 480};
    for (size_t i = 0; i < sizeof away_min / sizeof away_min[0]; i++) {
        linkwd_t w = {0};
        int64_t back = t0 + away_min[i] * min;
        linkwd_heard(&w, t0 - 30 * min);
        linkwd_ready(&w);
        linkwd_lost(&w, t0);
        linkwd_scan(&w, t0 + 500);
        CHECK(linkwd_check(&w, back - 1) == LW_OK);
        linkwd_scan(&w, back - 1000); /* the scan was restarted: still the same silence */
        linkwd_heard(&w, back + 500);
        CHECK(linkwd_check(&w, back + 500) == LW_OK && linkwd_check(&w, back + 10000) == LW_OK);
        /* It is back but never connects: both steps still come, counted from its return. */
        linkwd_lost(&w, back + 10000);
        linkwd_t again = w;
        CHECK(wd_failing(&w, back + 12000, 60 * min, LW_STACK_RESET) >= 9 * min);
        int64_t r = wd_failing(&again, back + 12000, 60 * min, LW_RESTART);
        CHECK(r > 29 * min && r <= 30 * min);
    }
    { /* In range all along and never ready: reset after 10 min, restart after 30. */
        linkwd_t w = {0}, v = {0};
        int64_t r = wd_failing(&w, t0, 60 * min, LW_STACK_RESET);
        CHECK(r > 10 * min && r < 10 * min + 5000);
        r = wd_failing(&v, t0, 60 * min, LW_RESTART);
        CHECK(r > 30 * min && r < 30 * min + 5000);
    }
    { /* A 5 min retry pause (rejected secret) is not silence: the reader was not listening. */
        linkwd_t w = {0};
        int64_t t = t0, restart = -1;
        for (; t < t0 + 60 * min && restart < 0; t += 5 * min) {
            linkwd_scan(&w, t);
            linkwd_heard(&w, t + 500);
            if (linkwd_check(&w, t + 500) == LW_RESTART)
                restart = t - t0;
            linkwd_lost(&w, t + 3000);
        }
        CHECK(restart == 35 * min);
    }
    { /* Linked: never. */
        linkwd_t w = {0};
        linkwd_lost(&w, t0);
        linkwd_heard(&w, t0 + 1000);
        linkwd_ready(&w);
        CHECK(linkwd_check(&w, t0 + 2000) == LW_OK && w.down_since == 0);
    }
}

static void test_view(void)
{
    pump_data_t d = {0};
    d.cgm_session = -1;
    ui_in_t in = {.pump = &d, .link_up = true, .mmol = true};
    view_t v;
    int64_t now = 1000000; /* local monotonic ms */

    view_compute(&in, now, &v); /* boot: nothing yet */
    CHECK(v.big == BIG_DASHES && !strcmp(v.bar, "NO DATA") && v.bar_alert && !v.current);

    d.have_egv = true;
    d.egv = (egv_t){.reading_time = 8 * 86400 + 14 * 3600 + 32 * 60, .mgdl = 223, .status = EGV_VALID, .trend_rate = 0};
    view_compute(&in, now, &v); /* reading but no pump clock yet */
    CHECK(v.big == BIG_DASHES && !strcmp(v.bar, "SYNCING") && !strcmp(v.clock, "14:32"));

    d.have_clock = true;
    d.clock_pump = d.egv.reading_time + 120;
    d.clock_mono_ms = now;
    d.have_hsm = true;
    d.hsm = (hsm_t){.trend_icon = 2};
    d.hsm_for_reading = d.egv.reading_time;
    view_compute(&in, now, &v); /* age 2 min, current */
    CHECK(v.big == BIG_VALUE && !strcmp(v.digits, "12.4") && !v.outlined && v.arrow == 2 && v.current &&
          !strcmp(v.bar, "PUMP OK") && !v.bar_alert && !strcmp(v.age, "2m") && !strcmp(v.clock, "14:32"));
    in.mmol = false;
    view_compute(&in, now, &v);
    CHECK(!strcmp(v.digits, "223"));
    in.mmol = true;
    /* IOB: one decimal, rounded half up; "--" when missing or older than IOB_FRESH_MS (6 min). */
    CHECK(!strcmp(v.iob, "--"));
    d.have_iob = true;
    d.iob = (iob_t){.milliunits = 2350, .type = 1};
    d.iob_mono_ms = now;
    view_compute(&in, now, &v);
    CHECK(!strcmp(v.iob, "2.4U") && v.current);
    d.iob.milliunits = 2349;
    view_compute(&in, now, &v);
    CHECK(!strcmp(v.iob, "2.3U"));
    d.iob.milliunits = 0;
    view_compute(&in, now + IOB_FRESH_MS, &v);
    CHECK(!strcmp(v.iob, "0.0U"));
    view_compute(&in, now + IOB_FRESH_MS + 1, &v);
    CHECK(!strcmp(v.iob, "--"));
    d.have_iob = false;
    /* Reader battery in the top bar: "" until the first reading, then clamped 0..100. */
    CHECK(!strcmp(v.batt, ""));
    in.have_batt = true;
    in.batt_pct = 78;
    view_compute(&in, now, &v);
    CHECK(!strcmp(v.batt, "78%"));
    in.batt_pct = 104;
    view_compute(&in, now, &v);
    CHECK(!strcmp(v.batt, "100%"));
    in.have_batt = false;

    view_compute(&in, now + 4 * 60000, &v); /* age exactly 6 min: still current */
    CHECK(v.current && !v.outlined && !strcmp(v.age, "6m"));
    view_compute(&in, now + 4 * 60000 + 1000, &v); /* just over 6 min: OLD */
    CHECK(v.big == BIG_VALUE && v.outlined && v.arrow == 0 && !v.current && !strcmp(v.bar, "OLD 6 MIN") && v.bar_alert);
    view_compute(&in, now + 7 * 60000, &v);
    CHECK(!strcmp(v.bar, "OLD 9 MIN"));
    view_compute(&in, now + 13 * 60000, &v); /* 15 min: still OLD */
    CHECK(v.big == BIG_VALUE && v.outlined);
    view_compute(&in, now + 21 * 60000, &v); /* 23 min: value removed */
    CHECK(v.big == BIG_DASHES && !strcmp(v.bar, "NO CURRENT DATA") && !strcmp(v.sub, "LAST 14:32 (23 MIN)"));

    in.link_up = false; /* link down: bar says so, value still ages out */
    in.link_down_since_ms = now - 2 * 60000;
    view_compute(&in, now, &v);
    CHECK(v.big == BIG_VALUE && !v.current && !strcmp(v.bar, "NO PUMP LINK 2m") && v.bar_alert);
    view_compute(&in, now + 8 * 60000, &v);
    CHECK(v.outlined && !strcmp(v.bar, "NO PUMP LINK 10m"));
    in.link_up = true;

    /* Pump time drifts only with the local monotonic clock: an ESP32 reboot that loses the
     * sync must not show a value until TimeSinceReset arrives again. */
    d.have_clock = false;
    view_compute(&in, now, &v);
    CHECK(v.big == BIG_DASHES && !strcmp(v.bar, "SYNCING"));
    d.have_clock = true;

    /* LO and HI are alerts, never the calm PUMP OK state (moonshot W3). */
    d.egv.status = EGV_LOW;
    view_compute(&in, now, &v);
    CHECK(v.big == BIG_LO && !v.current && v.alert == GA_LOW && !strcmp(v.bar, "LOW GLUCOSE") && v.bar_alert);
    d.egv.status = EGV_HIGH;
    view_compute(&in, now, &v);
    CHECK(v.big == BIG_HI && !v.current && v.alert == GA_HIGH && !strcmp(v.bar, "HIGH GLUCOSE") && v.bar_alert);
    d.egv.status = EGV_UNAVAILABLE;
    view_compute(&in, now, &v);
    CHECK(v.big == BIG_DASHES && !strcmp(v.sub, "NO CGM") && !v.current && v.alert == GA_NONE);

    /* CGMStatus only explains a missing reading (moonshot W13): a value the pump shows is shown. */
    d.cgm_session = 1;
    view_compute(&in, now, &v);
    CHECK(v.big == BIG_DASHES && !strcmp(v.sub, "WARMUP") && !strcmp(v.bar, "WARMUP"));
    d.cgm_session = 0;
    view_compute(&in, now, &v);
    CHECK(!strcmp(v.bar, "SENSOR OFF") && !strcmp(v.sub, "SENSOR OFF"));
    d.cgm_session = 3;
    view_compute(&in, now, &v);
    CHECK(!strcmp(v.bar, "SENSOR OFF"));
    d.cgm_session = 9; /* a state this firmware does not know: no guess */
    view_compute(&in, now, &v);
    CHECK(!strcmp(v.bar, "NO CGM"));
    d.egv.status = EGV_VALID;
    d.cgm_session = 1;
    view_compute(&in, now, &v);
    CHECK(v.big == BIG_VALUE && !strcmp(v.digits, "12.4") && v.current);
    d.cgm_session = 0; /* stopped, the last reading 60 min old: the sensor's reason first (W14) */
    view_compute(&in, now + 58 * 60000, &v);
    CHECK(v.big == BIG_DASHES && !strcmp(v.bar, "SENSOR OFF") && !strcmp(v.sub, "SENSOR OFF") &&
          !strcmp(v.age, "60m"));
    d.cgm_session = 2;
    view_compute(&in, now + 58 * 60000, &v);
    CHECK(!strcmp(v.sub, "LAST 14:32 (60 MIN)") && !strcmp(v.bar, "NO CURRENT DATA"));
    view_compute(&in, now + 1100 * 60000LL, &v);
    CHECK(!strcmp(v.sub, "LAST 14:32 (>999 MIN)") && !strcmp(v.age, ">999m"));
    /* readingTime 0 (real capture 000323..., status 4): no clock, no 999 MIN (W14). */
    egv_t keep = d.egv;
    d.egv = (egv_t){.reading_time = 0, .mgdl = 0, .status = EGV_UNAVAILABLE};
    view_compute(&in, now, &v);
    CHECK(v.big == BIG_DASHES && !strcmp(v.sub, "NO CGM") && !v.clock[0] && !v.age[0]);
    d.egv.status = EGV_VALID; /* even if it claims VALID */
    view_compute(&in, now, &v);
    CHECK(v.big == BIG_DASHES && !strcmp(v.sub, "NO CGM"));
    d.egv = keep;

    /* Arrow fallback from the trend rate when HomeScreenMirror is for an older reading. */
    d.hsm_for_reading = d.egv.reading_time - 300;
    d.egv.trend_rate = -2;
    view_compute(&in, now, &v);
    CHECK(v.arrow == 6);
    CHECK(trend_from_rate(-3) == 7 && trend_from_rate(0) == 4 && trend_from_rate(1) == 3 && trend_from_rate(3) == 1);

    in.problem = LP_PAIR_AGAIN;
    view_compute(&in, now, &v);
    CHECK(!strcmp(v.bar, "PAIR AGAIN") && !v.current);
    in.problem = LP_NONE;
    in.low_batt = true;
    view_compute(&in, now, &v);
    CHECK(!strcmp(v.bar, "LOW BATT") && !v.current);
    in.low_batt = false;

    /* Ride buffer: deduplicated by pump time, bounded. */
    static ride_t ride;
    ride_add(&ride, 100, 120);
    ride_add(&ride, 100, 120);
    CHECK(ride.count == 1);
    for (uint32_t t = 0; t < 400; t++)
        ride_add(&ride, 1000 + t * 300, 100);
    CHECK(ride.count == RIDE_MAX);
    /* RTC mirror check after a reset: points the pump clock calls the future go (moonshot G7). */
    uint32_t last = 1000 + 399 * 300;
    ride_prune_future(&ride, last + 300);
    CHECK(ride.count == RIDE_MAX);
    ride_prune_future(&ride, last - 10 * 300);
    CHECK(ride.count == RIDE_MAX - 9);
    bool none_future = true, oldest_kept = false;
    for (int i = 0; i < ride.count; i++) {
        none_future &= ride.pt[i].t <= last - 9 * 300;
        oldest_kept |= ride.pt[i].t == last - (RIDE_MAX - 1) * 300;
    }
    CHECK(none_future && oldest_kept);
    ride_add(&ride, last + 300, 90); /* the next add overwrites the oldest point, not a kept one */
    ride_add(&ride, last + 600, 90);
    int have_new = 0;
    for (int i = 0; i < ride.count; i++)
        have_new += ride.pt[i].t > last;
    CHECK(ride.count == RIDE_MAX - 7 && have_new == 2);
    ride_prune_future(&ride, 0);
    CHECK(ride.count == 0 && ride.head == 0);
}

/* ---- glucose alert screens (moonshot G1, G2), now clock (G6), off confirm bar (W17) ------ */
static void test_alerts(void)
{
    pump_data_t d = {0};
    d.cgm_session = 2;
    d.have_egv = d.have_clock = d.have_hsm = true;
    int64_t now = 50000;
    d.egv = (egv_t){.reading_time = 8 * 86400 + 9 * 3600 + 5 * 60, .mgdl = 120, .status = EGV_VALID};
    d.clock_pump = d.egv.reading_time + 60;
    d.clock_mono_ms = now;
    d.hsm = (hsm_t){.trend_icon = 4, .alert_icon = 255};
    d.hsm_for_reading = d.egv.reading_time;
    ui_in_t in = {.pump = &d, .link_up = true, .mmol = true};
    view_t v;

    view_compute(&in, now, &v);
    CHECK(v.current && v.alert == GA_NONE && !strcmp(v.now, "09:06") && !strcmp(v.clock, "09:05"));
    view_compute(&in, now + 61000, &v);
    CHECK(!strcmp(v.now, "09:07"));

    /* Threshold in the shown units, default 3.9 mmol/L = 70 mg/dL: what reads 3.9 alerts. */
    CHECK(mmol_tenths(69) == 38 && mmol_tenths(70) == 39 && mmol_tenths(71) == 39 && mmol_tenths(72) == 40);
    struct { int mgdl; bool mmol; int low; enum glu_alert want; } T[] = {
        {72, true, 0, GA_NONE},  {71, true, 0, GA_LOW},   {70, true, 0, GA_LOW},  {40, true, 0, GA_LOW},
        {71, false, 0, GA_NONE}, {70, false, 0, GA_LOW},  {81, true, 81, GA_LOW}, {82, true, 81, GA_NONE},
        {81, false, 81, GA_LOW}, {82, false, 81, GA_NONE},
    };
    for (size_t i = 0; i < sizeof T / sizeof T[0]; i++) {
        d.egv.mgdl = (uint16_t)T[i].mgdl;
        in.mmol = T[i].mmol;
        in.low_mgdl = T[i].low;
        view_compute(&in, now, &v);
        CHECK(v.alert == T[i].want);
        CHECK(T[i].want == GA_NONE ? v.current && !strcmp(v.bar, "PUMP OK")
                                   : !v.current && !strcmp(v.bar, "LOW GLUCOSE") && v.bar_alert);
    }
    in.mmol = true;
    in.low_mgdl = 0;

    /* The pump's own LOW / HIGH alert icon, only when it belongs to the shown reading. */
    d.egv.mgdl = 120;
    d.hsm.alert_icon = ALERT_ICON_LOW;
    view_compute(&in, now, &v);
    CHECK(v.alert == GA_LOW && !strcmp(v.digits, "6.7") && !v.current);
    d.hsm_for_reading = d.egv.reading_time - 300;
    view_compute(&in, now, &v);
    CHECK(v.alert == GA_NONE && v.current);
    d.hsm_for_reading = d.egv.reading_time;
    d.hsm.alert_icon = ALERT_ICON_HIGH;
    d.egv.mgdl = 250;
    view_compute(&in, now, &v);
    CHECK(v.alert == GA_HIGH && !strcmp(v.bar, "HIGH GLUCOSE") && !v.current);
    d.hsm.alert_icon = 255;

    /* Old (outlined) low value: still LOW; expired: no value, so no alert. */
    d.egv.mgdl = 65;
    view_compute(&in, now + 8 * 60000, &v);
    CHECK(v.outlined && v.alert == GA_LOW && !strcmp(v.bar, "OLD 9 MIN"));
    view_compute(&in, now + 20 * 60000, &v);
    CHECK(v.big == BIG_DASHES && v.alert == GA_NONE && !strcmp(v.bar, "NO CURRENT DATA"));

    /* Link down with a fresh low value: the link problem keeps the bar, the screen still inverts. */
    in.link_up = false;
    in.link_down_since_ms = now - 60000;
    view_compute(&in, now, &v);
    CHECK(v.alert == GA_LOW && !strcmp(v.bar, "NO PUMP LINK 1m"));
    in.link_up = true;

    /* Falling fast: double-down arrow on a fresh value under 5.5 mmol/L. */
    d.hsm.trend_icon = 7;
    d.egv.mgdl = 98;
    view_compute(&in, now, &v);
    CHECK(v.alert == GA_FALLING && !strcmp(v.bar, "FALLING FAST") && v.arrow == 7 && !v.current);
    d.egv.mgdl = 99;
    view_compute(&in, now, &v);
    CHECK(v.alert == GA_NONE && v.current);
    d.egv.mgdl = 98;
    d.hsm.trend_icon = 6;
    view_compute(&in, now, &v);
    CHECK(v.alert == GA_NONE);
    d.hsm.trend_icon = 7;
    d.egv.mgdl = 66; /* low and falling: LOW wins */
    view_compute(&in, now, &v);
    CHECK(v.alert == GA_LOW && !strcmp(v.bar, "LOW GLUCOSE"));
    d.egv.mgdl = 98;
    view_compute(&in, now + 7 * 60000, &v); /* old: no arrow, no emphasis */
    CHECK(v.alert == GA_NONE && v.arrow == 0);
    d.hsm_for_reading = d.egv.reading_time - 300; /* fallback arrow from the rate */
    d.egv.trend_rate = -3;
    view_compute(&in, now, &v);
    CHECK(v.alert == GA_FALLING && v.arrow == 7);
    d.hsm_for_reading = d.egv.reading_time;
    d.hsm.trend_icon = 4;

    /* Off armed: its own bar, whatever else is going on. */
    in.off_armed = true;
    view_compute(&in, now, &v);
    CHECK(!strcmp(v.bar, "HOLD AGAIN = OFF") && !v.current);
    in.off_armed = false;

    /* Never PUMP OK beside an alert, whatever the order of the other inputs. */
    for (int mg = 30; mg < 420; mg += 7)
        for (int st = EGV_VALID; st <= EGV_HIGH; st++)
            for (int icon = 0; icon < 3; icon++) {
                d.egv.mgdl = (uint16_t)mg;
                d.egv.status = (uint8_t)st;
                d.hsm.alert_icon = icon == 0 ? 255 : icon == 1 ? ALERT_ICON_LOW : ALERT_ICON_HIGH;
                d.hsm.trend_icon = (uint8_t)(mg % 8);
                view_compute(&in, now, &v);
                CHECK((v.alert == GA_NONE) == v.current);
                CHECK(v.alert == GA_NONE || strcmp(v.bar, "PUMP OK"));
            }
}

static void test_stats(void)
{
    ride_stats_t s;
    stats_start(&s);
    stats_tick(&s, false, 5000); /* boot: not a gap until the link has been up */
    CHECK(s.longest_gap_ms == 0 && s.drops == 0 && s.ride_ms == 5000);
    stats_tick(&s, true, 100);
    CHECK(s.connects == 1 && s.link_up_ms == 100);
    stats_tick(&s, true, 60000);
    stats_tick(&s, false, 100);
    stats_tick(&s, false, 30000);
    stats_tick(&s, true, 100);
    stats_tick(&s, false, 100);
    stats_tick(&s, false, 5000);
    CHECK(s.drops == 2 && s.connects == 2 && s.longest_gap_ms == 30100 && s.gap_ms == 5100);
    stats_rssi(&s, -70);
    stats_rssi(&s, -90);
    stats_rssi(&s, 127); /* not available */
    stats_rssi(&s, -80);
    CHECK(s.rssi_min == -90 && s.rssi_last == -80 && s.rssi_n == 3 && s.rssi_sum == -240);
    stats_low(&s, true);
    stats_low(&s, true);
    stats_low(&s, false);
    stats_low(&s, true);
    CHECK(s.low_alerts == 2);
    stats_reading(&s);
    stats_power(&s, 3900, 12);
    stats_power(&s, 3750, -3);
    stats_power(&s, -1, 20);
    CHECK(s.vbat_min_mv == 3750 && s.air_min_c == -3 && s.readings == 1);
    s.resets = 1;
    char out[300];
    stats_format(&s, out, sizeof out);
    CHECK(!strcmp(out, "0 h 01 min, link up 59%, 2 drops, longest gap 0 min 30 s, 1 readings, 2 low alerts, "
                       "RSSI min -90 avg -80 dBm, battery min 3.75 V, air min -3 C, 1 resets, 0 power losses"));
    char tiny[20];
    stats_format(&s, tiny, sizeof tiny); /* truncates, never overruns */
    CHECK(strlen(tiny) == sizeof tiny - 1);
    stats_start(&s);
    stats_format(&s, out, sizeof out);
    CHECK(!strcmp(out, "0 h 00 min, link up 0%, 0 drops, longest gap 0 min 00 s, 0 readings, 0 low alerts, "
                       "0 resets, 0 power losses"));
}

/* ---- post-ride upload body (G18): the golden file is the one test-rides.mjs posts ---------- */
static void test_ridelog(void)
{
    ride_rec_t r;
    memset(&r, 0, sizeof r);
    r.version = RIDELOG_VERSION;
    for (int i = 0; i < 8; i++)
        r.id[i] = (uint8_t)(0x10 * i + 0x0f);
    stats_start(&r.stats);
    r.stats.ride_ms = 7200000;
    r.stats.link_up_ms = 6900000;
    r.stats.longest_gap_ms = 120000;
    r.stats.connects = 2;
    r.stats.drops = 1;
    r.stats.low_alerts = 1;
    stats_rssi(&r.stats, -55);
    stats_rssi(&r.stats, -88);
    stats_rssi(&r.stats, -70);
    stats_power(&r.stats, 3870, -2);
    const uint32_t t0 = 581162400; /* 2026-06-01 10:00 on the pump clock */
    static const uint16_t mg[] = {112, 98, 72, RIDE_LO_MGDL};
    for (int i = 0; i < 4; i++) {
        ride_add(&r.ride, t0 + 300u * i, mg[i]);
        stats_reading(&r.stats);
    }
    CHECK(power_log_maybe(&r.power, 0, t0, 3990, 18));
    CHECK(!power_log_maybe(&r.power, POWER_LOG_EVERY_MS - 1, t0 + 600, 3900, 10)); /* not due yet */
    CHECK(power_log_maybe(&r.power, POWER_LOG_EVERY_MS, 0, 3870, -2)); /* pump clock unknown: t 0 */

    static char out[RIDELOG_JSON_MAX];
    int n = ridelog_json(&r, "a1b2c3d4e5f6", "v1.2-3-gabc\"<x>", out, sizeof out);
    char gold[2048] = {0};
    FILE *f = fopen("ride_upload.fixture.json", "r");
    CHECK(f != NULL);
    if (f) {
        size_t k = fread(gold, 1, sizeof gold - 1, f);
        fclose(f);
        while (k && (gold[k - 1] == '\n' || gold[k - 1] == '\r'))
            gold[--k] = 0;
    }
    CHECK(n == (int)strlen(out) && !strcmp(out, gold));
    if (strcmp(out, gold))
        fprintf(stderr, "ridelog_json:\n%s\n", out);

    /* Too small: refused whole, nothing past the buffer, an empty string left. */
    char *small = malloc((size_t)n);
    CHECK(ridelog_json(&r, "a1b2c3d4e5f6", "v1.2-3-gabc\"<x>", small, (size_t)n - 3) == -1 && small[0] == 0);
    CHECK(ridelog_json(&r, "a1b2c3d4e5f6", "v1.2-3-gabc\"<x>", small, (size_t)n) == -1);
    free(small);

    /* The widest record: full rings, 10-digit times, every optional field. Fits the bound. */
    memset(&r, 0xff, sizeof r);
    r.ride.head = RIDE_MAX - 1;
    r.ride.count = RIDE_MAX;
    r.power.head = 5;
    r.power.count = POWER_LOG_MAX;
    for (int i = 0; i < POWER_LOG_MAX; i++)
        r.power.pt[i].air_c = -100;
    r.stats.rssi_min = r.stats.rssi_last = -127;
    r.stats.rssi_sum = -127 * 65535;
    r.stats.air_min_c = -100;
    n = ridelog_json(&r, "ffffffffffff", "0123456789abcdef0123456789abcdef0123", out, sizeof out);
    CHECK(n > 0 && n < RIDELOG_JSON_MAX);
    CHECK(strstr(out, "[4294967295,65535,-100]]}") != NULL);
    /* A damaged ring (RTC garbage) is sent empty, never read out of bounds. */
    r.ride.count = RIDE_MAX + 1;
    r.power.head = -1;
    n = ridelog_json(&r, "ffffffffffff", "", out, sizeof out);
    CHECK(n > 0 && strstr(out, "\"glucose\":[],\"power\":[]}") != NULL);
    /* The ring keeps the newest POWER_LOG_MAX samples, oldest first in the body. */
    power_log_t p = {0};
    for (uint32_t i = 0; i < POWER_LOG_MAX + 2; i++)
        CHECK(power_log_maybe(&p, i * POWER_LOG_EVERY_MS, 1000 + i, 3800, 5));
    memset(&r, 0, sizeof r);
    r.power = p;
    stats_start(&r.stats);
    n = ridelog_json(&r, "000000000000", "", out, sizeof out);
    CHECK(strstr(out, "\"power\":[[1002,3800,5],") != NULL && strstr(out, ",[1049,3800,5]]}") != NULL);

    /* Setup page form values and the upload settings check. */
    char v[64];
    strcpy(v, "My+Home%20Wi%2dFi%21");
    CHECK(form_decode(v) && !strcmp(v, "My Home Wi-Fi!"));
    strcpy(v, "https%3A%2F%2Fr.example%2Freader%2Frides");
    CHECK(form_decode(v) && !strcmp(v, "https://r.example/reader/rides"));
    strcpy(v, "tok%0D%0AX-Evil:+1"); /* a header split */
    CHECK(!form_decode(v));
    strcpy(v, "bad%2");
    CHECK(!form_decode(v));
    strcpy(v, "bad%zz");
    CHECK(!form_decode(v));
    CHECK(upload_cfg_check("Home", "", "https://r.example/reader/rides", "t0k") == NULL);
    CHECK(upload_cfg_check("Home", "12345678", "http://192.168.1.5:3033/reader/rides", "t0k") == NULL);
    CHECK(upload_cfg_check("", "12345678", "https://r.example/x", "t") != NULL);
    CHECK(upload_cfg_check("012345678901234567890123456789012", "", "https://r.example/x", "t") != NULL);
    CHECK(upload_cfg_check("Home", "short", "https://r.example/x", "t") != NULL);
    CHECK(upload_cfg_check("Home", "", "ftp://r.example/x", "t") != NULL);
    CHECK(upload_cfg_check("Home", "", "https://", "t") != NULL);
    CHECK(upload_cfg_check("Home", "", "https:///x", "t") != NULL);
    CHECK(upload_cfg_check("Home", "", "https://r.example/a b", "t") != NULL);
    CHECK(upload_cfg_check("Home", "", "https://r.example/x", "") != NULL);
    CHECK(upload_cfg_check("Home", "", "https://r.example/x", "a b") != NULL);
}

/* ---- screens: write PBMs so a person can look at every state ------------------------------ */
static void pbm(const char *dir, const char *name, const fb_t *fb)
{
    char path[512];
    snprintf(path, sizeof path, "%s/%s.pbm", dir, name);
    FILE *f = fopen(path, "wb");
    if (!f)
        return;
    fprintf(f, "P4\n%d %d\n", FB_W, FB_H);
    fwrite(fb->px, 1, FB_BYTES, f);
    fclose(f);
}

static int pix(const fb_t *fb, int x, int y) { return fb->px[(y * FB_W + x) >> 3] >> (7 - (x & 7)) & 1; }

/* ---- battery log: a fake NOR flash of 3 sectors (writes only clear bits, erases whole sectors) ---- */
#define BL_SECTORS 3
static uint8_t nor[BL_SECTORS * BATTLOG_SECTOR];
static int nor_erases[BL_SECTORS], nor_write_max = BATTLOG_REC_SIZE;
static bool nor_read(uint32_t off, void *buf, size_t len)
{
    memcpy(buf, nor + off, len);
    return true;
}
static bool nor_write(uint32_t off, const void *buf, size_t len)
{
    for (size_t i = 0; i < len && i < (size_t)nor_write_max; i++) /* fewer bytes: power lost mid-write */
        nor[off + i] &= ((const uint8_t *)buf)[i];
    return true;
}
static bool nor_erase(uint32_t off, size_t len)
{
    CHECK(off % BATTLOG_SECTOR == 0 && len % BATTLOG_SECTOR == 0 && off + len <= sizeof nor);
    memset(nor + off, 0xFF, len);
    for (size_t s = off / BATTLOG_SECTOR; s < (off + len) / BATTLOG_SECTOR; s++)
        nor_erases[s]++;
    return true;
}

static enum battlog_cmd feed_line(battlog_line_t *l, const char *s)
{
    enum battlog_cmd c = BLC_NONE;
    for (; *s; s++)
        c = battlog_cmd_feed(l, *s);
    return c;
}

static void test_battlog(void)
{
    static const battlog_io_t io = {nor_read, nor_write, nor_erase};
    battlog_rec_t in = {.seq = 0x01020304, .uptime_s = 86400, .pump_s = 599000000, .mv = 3812, .pct = 57,
                        .event = BL_USB, .charger = 1, .usb = true, .link = true, .reset = 15}, out;
    uint8_t b[BATTLOG_REC_SIZE], bad[BATTLOG_REC_SIZE];
    battlog_encode(&in, b);
    CHECK(battlog_decode(b, &out));
    CHECK(out.seq == 0x01020304 && out.uptime_s == 86400 && out.pump_s == 599000000 && out.mv == 3812 &&
          out.pct == 57 && out.event == BL_USB && out.charger == 1 && out.usb && out.link && out.reset == 15);
    for (int i = 0; i < BATTLOG_REC_SIZE * 8; i++) { /* any flipped bit is caught */
        memcpy(bad, b, sizeof b);
        bad[i / 8] ^= (uint8_t)(1 << i % 8);
        CHECK(!battlog_decode(bad, &out));
    }
    memset(bad, 0xFF, sizeof bad);
    CHECK(!battlog_decode(bad, &out)); /* blank flash */
    memset(bad, 0, sizeof bad);
    CHECK(!battlog_decode(bad, &out));

    char row[BATTLOG_CSV_MAX];
    battlog_csv(&in, row, sizeof row);
    CHECK(!strcmp(row, "batlog,16909060,usb,86400,2026-12-24 20:53:20,3812,57,1,charging,1,CPU lockup"));
    battlog_rec_t none = {.pct = 0xFF, .charger = BATTLOG_CHG_UNKNOWN};
    battlog_csv(&none, row, sizeof row);
    CHECK(!strcmp(row, "batlog,0,,0,,,,0,,0,"));
    battlog_rec_t boot = {.seq = 90, .uptime_s = 2, .mv = 4013, .pct = 79, .event = BL_BOOT,
                          .charger = BATTLOG_CHG_UNKNOWN, .usb = true, .reset = 3};
    battlog_csv(&boot, row, sizeof row);
    CHECK(!strcmp(row, "batlog,90,boot,2,,4013,79,1,,0,software"));
    /* The same record as firmware without the reset reason wrote it (seq 90 of a real log). */
    static const uint8_t old[18] = {90, 0, 0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0xAD, 0x0F, 79, 0x11, 0xFF, 1};
    memcpy(b, old, sizeof old);
    uint16_t crc = crc16(b, 18);
    b[18] = (uint8_t)crc;
    b[19] = (uint8_t)(crc >> 8);
    CHECK(battlog_decode(b, &out) && out.usb && !out.link && out.reset == 0);
    battlog_rec_t wide = {UINT32_MAX, UINT32_MAX, UINT32_MAX, UINT16_MAX, 254, BL_LOWBATT, 3, true, true, 5};
    CHECK(battlog_csv(&wide, row, sizeof row) < (int)sizeof row);

    /* A flash that held something else: nothing in it reads as a record. */
    battlog_t l;
    host_rng(NULL, nor, sizeof nor);
    CHECK(battlog_open(&l, &io, BL_SECTORS) && l.next == 0 && l.cap == 612);

    /* Two and a half turns; reopened (rebooted) at every step around the sector and ring edges. */
    for (uint32_t i = 0; i < 1530; i++) {
        battlog_rec_t r = {.uptime_s = i * 120, .mv = 4000, .pct = 90, .event = BL_PERIODIC};
        CHECK(battlog_append(&l, &r) && r.seq == i);
        if (i % 204 < 2 || i % 204 > 201) {
            CHECK(battlog_open(&l, &io, BL_SECTORS) && l.next == i + 1);
            CHECK(battlog_read(&l, i, &out) && out.uptime_s == i * 120);
        }
    }
    CHECK(nor_erases[0] == 3 && nor_erases[1] == 3 && nor_erases[2] == 2);
    int kept = 0;
    uint32_t oldest = UINT32_MAX;
    for (uint32_t s = battlog_first(&l); s < l.next; s++)
        if (battlog_read(&l, s, &out)) {
            CHECK(out.seq == s && out.uptime_s == s * 120);
            if (oldest == UINT32_MAX)
                oldest = s;
            kept++;
        }
    CHECK(kept == 510 && oldest == 1020); /* two full sectors and the half-filled one, no gaps */

    /* Power lost in the middle of a write: that record is gone, the ones around it stay. */
    battlog_rec_t r = {.mv = 3500};
    nor_write_max = 9;
    battlog_append(&l, &r);
    nor_write_max = BATTLOG_REC_SIZE;
    CHECK(battlog_open(&l, &io, BL_SECTORS) && l.next == 1530);
    CHECK(battlog_append(&l, &r) && r.seq == 1531);
    CHECK(battlog_open(&l, &io, BL_SECTORS) && l.next == 1532);
    CHECK(battlog_read(&l, 1529, &out) && !battlog_read(&l, 1530, &out) && battlog_read(&l, 1531, &out) &&
          out.mv == 3500);

    CHECK(battlog_clear(&l) && battlog_open(&l, &io, BL_SECTORS) && l.next == 0);
    CHECK(battlog_append(&l, &r) && r.seq == 0 && battlog_read(&l, 0, &out));

    battlog_line_t line = {0};
    CHECK(feed_line(&line, "batlog\r") == BLC_DUMP && feed_line(&line, "\n") == BLC_NONE);
    CHECK(feed_line(&line, "batlog clear\r\n") == BLC_NONE); /* the \n after \r is an empty line */
    CHECK(feed_line(&line, "batlog clear\n") == BLC_CLEAR);
    CHECK(feed_line(&line, "batlog clear, please, all of it\n") == BLC_NONE);
    CHECK(feed_line(&line, "xbatlog\n") == BLC_NONE && feed_line(&line, "batlog\n") == BLC_DUMP);
}

static void test_screens(const char *dir)
{
    static fb_t fb;
    static ride_t ride;
    pump_data_t d = {0};
    d.cgm_session = 2;
    d.have_egv = d.have_clock = d.have_hsm = true;
    d.egv = (egv_t){.reading_time = 8 * 86400 + 14 * 3600 + 32 * 60, .mgdl = 223, .status = EGV_VALID};
    d.clock_pump = d.egv.reading_time + 120;
    d.hsm = (hsm_t){.trend_icon = 3};
    d.hsm_for_reading = d.egv.reading_time;
    for (int i = 0; i < 24; i++)
        if (i < 10 || i > 13) /* a link-loss gap */
            ride_add(&ride, d.egv.reading_time - (uint32_t)(23 - i) * 300, (uint16_t)(150 + i * 4 + (i % 3) * 6));
    d.have_iob = true; /* 12.4 U: the widest IOB the bar must hold beside the age and PUMP OK */
    d.iob = (iob_t){.milliunits = 12400, .type = 1};
    ui_in_t in = {.pump = &d, .link_up = true, .mmol = true, .have_batt = true, .batt_pct = 100};
    view_t v;
    int64_t pn = d.clock_pump;
    struct { const char *name; int64_t dt; int arrow; bool link; int status; int mgdl; int icon; enum glu_alert want; } cases[] = {
        {"current", 0, 3, true, EGV_VALID, 223, 255, GA_NONE},
        {"double_up", 0, 1, true, EGV_VALID, 223, 255, GA_NONE},
        {"down", 0, 6, true, EGV_VALID, 223, 255, GA_NONE},
        {"old_9min", 7 * 60000, 3, true, EGV_VALID, 223, 255, GA_NONE},
        {"no_current_data", 21 * 60000, 3, true, EGV_VALID, 223, 255, GA_NONE},
        {"no_link_2min", 0, 4, false, EGV_VALID, 223, 255, GA_NONE},
        {"lo", 0, 0, true, EGV_LOW, 39, 255, GA_LOW},
        {"low_value", 0, 6, true, EGV_VALID, 62, 255, GA_LOW},
        {"low_icon", 0, 5, true, EGV_VALID, 75, ALERT_ICON_LOW, GA_LOW},
        {"low_old", 8 * 60000, 6, true, EGV_VALID, 62, 255, GA_LOW},
        {"low_no_link", 0, 6, false, EGV_VALID, 62, 255, GA_LOW},
        {"falling_fast", 0, 7, true, EGV_VALID, 90, 255, GA_FALLING},
        {"high_icon", 0, 2, true, EGV_VALID, 290, ALERT_ICON_HIGH, GA_HIGH},
        {"hi", 0, 0, true, EGV_HIGH, 401, 255, GA_HIGH},
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        d.hsm.trend_icon = (uint8_t)cases[i].arrow;
        d.hsm.alert_icon = (uint8_t)cases[i].icon;
        d.egv.status = (uint8_t)cases[i].status;
        d.egv.mgdl = (uint16_t)cases[i].mgdl;
        in.link_up = cases[i].link;
        in.link_down_since_ms = -2 * 60000;
        view_compute(&in, cases[i].dt, &v);
        CHECK(v.alert == cases[i].want && (v.alert == GA_NONE || strcmp(v.bar, "PUMP OK")));
        render_main(&fb, &v, &ride, pn + cases[i].dt / 1000, (unsigned)i);
        /* LOW inverts the whole screen: the empty gap left of the right column turns black. */
        CHECK(pix(&fb, 199, 50) == (v.alert == GA_LOW));
        /* The live-ness strip swaps edges on every refresh. */
        int sl = (i & 1) ? FB_W - 3 : 2, so = (i & 1) ? 2 : FB_W - 3, inv = v.alert == GA_LOW;
        CHECK(pix(&fb, sl, 60) != inv && pix(&fb, so, 60) == inv && pix(&fb, sl, 127) != inv);
        if (dir)
            pbm(dir, cases[i].name, &fb);
    }
    d.egv.mgdl = 223;
    d.egv.status = EGV_VALID;
    d.hsm.alert_icon = 255;
    /* IOB sits in the top bar between the reading age and PUMP OK, and gives way to a long bar. */
    view_compute(&in, 0, &v);
    CHECK(!strcmp(v.iob, "12.4U") && !strcmp(v.batt, "100%") && !strcmp(v.bar, "PUMP OK"));
    CHECK(!render_main(&fb, &v, &ride, pn, 0)); /* full bar: no room for the age */
    int lit = 0;
    for (int x = 175; x < FB_W - 9 - 82 - 2; x++) /* after the widest IOB, before PUMP OK: the battery */
        for (int y = 3; y < 18; y++)
            lit += pix(&fb, x, y);
    CHECK(lit > 0);
    in.link_up = false;
    in.link_down_since_ms = -12 * 60000;
    view_compute(&in, 0, &v);
    CHECK(!strcmp(v.bar, "NO PUMP LINK 12m") && !strcmp(v.iob, "12.4U"));
    render_main(&fb, &v, &ride, pn, 0);
    lit = 0;
    for (int x = 70; x < FB_W - 9 - (16 * 12 - 2) - 2; x++) /* after the clock, before the bar */
        for (int y = 0; y < 20; y++)
            lit += !pix(&fb, x, y); /* the bar is inverted: dark text on black would be 0 */
    CHECK(lit == 0);
    in.link_up = true;
    d.have_iob = false;
    in.have_batt = false;
    view_compute(&in, 0, &v);
    CHECK(!strcmp(v.age, "2m") && render_main(&fb, &v, &ride, pn, 0)); /* room: the age is drawn */
    d.have_iob = in.have_batt = true;
    in.off_armed = true; /* first 3 s hold */
    view_compute(&in, 0, &v);
    render_main(&fb, &v, &ride, pn, 0);
    CHECK(pix(&fb, 150, 5) == 1); /* inverted bar */
    if (dir)
        pbm(dir, "hold_again_off", &fb);
    in.off_armed = false;
    d.cgm_session = 0;
    view_compute(&in, 70 * 60000, &v);
    render_main(&fb, &v, &ride, pn + 70 * 60, 0);
    if (dir)
        pbm(dir, "sensor_off_old", &fb);
    d.cgm_session = 2;
    /* Long link loss with an expired reading, a sensor warm-up, and a pairing step. */
    d.egv.status = EGV_VALID;
    in.link_up = false;
    in.link_down_since_ms = 0;
    view_compute(&in, 130 * 60000, &v);
    CHECK(!strcmp(v.bar, "NO PUMP LINK >99m") && v.big == BIG_DASHES);
    render_main(&fb, &v, &ride, pn + 130 * 60, 1);
    if (dir)
        pbm(dir, "no_link_130min", &fb);
    in.link_up = true;
    d.cgm_session = 1;
    view_compute(&in, 0, &v);
    render_main(&fb, &v, &ride, pn, 2);
    if (dir)
        pbm(dir, "warmup", &fb);
    d.cgm_session = 2;
    in.pairing_step = "JPAKE 3/4";
    d.have_egv = false;
    view_compute(&in, 0, &v);
    render_main(&fb, &v, &ride, pn, 3);
    if (dir)
        pbm(dir, "pairing_bar", &fb);
    in.pairing_step = NULL;
    d.have_egv = true;
    render_message(&fb, "NO DATA", "CONNECTING", NULL);
    CHECK(fb.px[0] == 0xFF); /* inverted band */
    if (dir) {
        pbm(dir, "boot_no_data", &fb);
        render_message(&fb, "OFF - BATTERY", "CHARGE ME", "3.41 V");
        pbm(dir, "off_battery", &fb);
        render_message(&fb, "OFF", "PRESS BUTTON", NULL); /* power_off() */
        pbm(dir, "off", &fb);
        render_message(&fb, "OFF", "PRESS BUTTON", "NO PUMP 3 HOURS");
        pbm(dir, "off_no_pump", &fb);
        render_message(&fb, "SETUP WIFI", "WIFI DIRTBIKE-3F2A", "PASS 48213977");
        pbm(dir, "setup", &fb);
        render_message(&fb, "PAIRING", "JPAKE 2/4", "KEEP PUMP CLOSE");
        pbm(dir, "pairing", &fb);
        render_message(&fb, "NO DATA", "POWER LOST", "CHECK BATTERY"); /* hold-up stop (G9) */
        pbm(dir, "power_lost", &fb);
    }
}

static int cli_write(void *u, const packets_t *p)
{
    (void)u;
    char h[64];
    printf("W ");
    for (int i = 0; i < p->count; i++) {
        tohex(p->data[i], p->len[i], h);
        fputs(h, stdout);
    }
    printf("\n");
    fflush(stdout);
    return 0;
}

static int cli_noop(void *u)
{
    (void)u;
    return 0;
}

/* One handshake against an external server (PumpX2 cliparser jpake-server) over stdin/stdout. */
static int client_mode(const char *code, const char *secret_hex)
{
    static session_t s;
    pump_data_t d = {0};
    uint8_t secret[32], seed[8];
    FILE *ur = fopen("/dev/urandom", "rb");
    if (ur && fread(seed, 1, 8, ur) == 8)
        memcpy(&rng_state, seed, 8);
    if (ur)
        fclose(ur);
    if (secret_hex)
        unhex(secret_hex, secret);
    session_io_t io = {cli_write, cli_noop, NULL, NULL, host_rng, NULL};
    if (session_start(&s, &io, &d, strcmp(code, "-") ? code : NULL, secret_hex ? secret : NULL, 0)) {
        printf("FAIL start\n");
        return 1;
    }
    char line[1024];
    while (fgets(line, sizeof line, stdin)) {
        if (line[0] != 'N')
            continue;
        uint8_t pkt[200];
        size_t n = unhex(line + 2, pkt);
        enum sess_result r = session_notify(&s, CHR_AUTHORIZATION, pkt, n, 0);
        if (s.authed) {
            char h[65];
            tohex(s.jp.secret, 32, h);
            printf("OK %s retries %d\n", h, s.jp.write_retries);
            return 0;
        }
        if (r != SESS_RUN && r != SESS_PAIRED) {
            printf("FAIL %d %s\n", r, s.last_error);
            return 1;
        }
    }
    printf("FAIL eof\n");
    return 1;
}

/* Stand-in for `cliparser jpake-server`: same stdin/stdout line format, fake pump inside. */
static int server_mode(const char *code, const char *secret_hex)
{
    static fake_pump_t pump;
    uint8_t secret[32];
    if (secret_hex)
        unhex(secret_hex, secret);
    pump_init(&pump, code, secret_hex ? secret : NULL);
    char line[2048];
    while (!pump.authed && fgets(line, sizeof line, stdin)) {
        uint8_t msg[400];
        size_t n = unhex(line, msg);
        for (size_t off = 0; off < n; off += PKT_MAX)
            pump_write(&pump, CHR_AUTHORIZATION, msg + off, n - off < PKT_MAX ? n - off : PKT_MAX);
        for (int i = 0; i < pump.nout; i++) {
            char h[400];
            tohex(pump.out[i].d, pump.out[i].n, h);
            printf("JPAKE_%d: {\"packets\": [\"%s\"]}\n", i, h);
        }
        if (!pump.nout)
            break;
        pump.nout = 0;
        fflush(stdout);
    }
    char h[65];
    tohex(pump.secret, 32, h);
    if (pump.authed)
        printf("{\"derivedSecret\": \"%s\"}\n", h);
    else
        printf("{\"error\": \"not authenticated\"}\n");
    pump_free(&pump);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc >= 3 && !strcmp(argv[1], "jpake-server"))
        return server_mode(argv[2], NULL);
    if (argc >= 4 && !strcmp(argv[1], "jpake-server-resume"))
        return server_mode(argv[2], argv[3]);
    if (argc >= 3 && !strcmp(argv[1], "--client"))
        return client_mode(argv[2], argc > 3 ? argv[3] : NULL);
    if (argc == 5 && !strcmp(argv[1], "--frame")) { /* for tools/crosscheck.py */
        static const enum req by_op[256] = {[0x22] = REQ_EGV, [0x36] = REQ_TIME_SINCE_RESET, [0x38] = REQ_HOME_SCREEN};
        uint8_t cargo[200];
        size_t n = unhex(argv[4], cargo);
        unsigned op = (unsigned)strtoul(argv[3], NULL, 16);
        enum req r = op == 0x26 ? REQ_JPAKE3 : op == 0x28 ? REQ_JPAKE4 : op == 0x20 ? REQ_JPAKE1A : by_op[op];
        packets_t p;
        if (req_encode(r, (uint8_t)atoi(argv[2]), cargo, n, &p))
            return 1;
        for (int i = 0; i < p.count; i++) {
            char h[64];
            tohex(p.data[i], p.len[i], h);
            printf("%s\n", h);
        }
        return 0;
    }
    if (argc == 4 && !strcmp(argv[1], "--hkdf")) {
        uint8_t salt[8], ikm[32], out[32];
        unhex(argv[2], salt);
        unhex(argv[3], ikm);
        char h[65];
        jpake_session_key(ikm, salt, out);
        tohex(out, 32, h);
        printf("%s\n", h);
        return 0;
    }
    test_framing();
    test_safety();
    test_jpake_vectors();
    test_policy();
    test_view();
    test_alerts();
    test_stats();
    test_ridelog();
    test_battlog();
    test_linkwd();
    test_session();
    test_handshakes(getenv("HANDSHAKES") ? atoi(getenv("HANDSHAKES")) : 2000);
    test_screens(argc > 1 ? argv[1] : NULL);
    printf("%d checks, %d failures\n", checks, fails);
    return fails != 0;
}
