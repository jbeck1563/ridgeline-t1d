#include "jpake.h"

#include <string.h>

#include "mbedtls/hkdf.h"
#include "mbedtls/md.h"
#include "mbedtls/platform_util.h"

#define WRITE_TRIES 8 /* report 2.6: retry a short ZKP scalar write, fail loudly after 8 */

int jpake_start_code(jpake_t *jp, const char code[6], rng_fn rng, void *rng_ctx)
{
    memset(jp, 0, sizeof *jp);
    mbedtls_ecjpake_init(&jp->ctx);
    jp->rng = rng;
    jp->rng_ctx = rng_ctx;
    jp->step = JP_1A;
    return mbedtls_ecjpake_setup(&jp->ctx, MBEDTLS_ECJPAKE_CLIENT, MBEDTLS_MD_SHA256,
                                 MBEDTLS_ECP_DP_SECP256R1, (const unsigned char *)code, 6);
}

int jpake_start_secret(jpake_t *jp, const uint8_t secret[32], rng_fn rng, void *rng_ctx)
{
    memset(jp, 0, sizeof *jp);
    mbedtls_ecjpake_init(&jp->ctx);
    jp->rng = rng;
    jp->rng_ctx = rng_ctx;
    memcpy(jp->secret, secret, 32);
    jp->step = JP_3;
    return 0;
}

void jpake_free(jpake_t *jp)
{
    mbedtls_ecjpake_free(&jp->ctx);
    mbedtls_platform_zeroize(jp, sizeof *jp);
}

int jpake_walk(const uint8_t *buf, size_t len, int count)
{
    size_t p = 0;
    for (int i = 0; i < count * 3; i++) {
        if (p >= len)
            return -1;
        p += 1 + (size_t)buf[p];
        if (p > len)
            return -1;
    }
    return (int)p;
}

int jpake_session_key(const uint8_t secret[32], const uint8_t nonce3[8], uint8_t out[32])
{
    return mbedtls_hkdf(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), nonce3, 8, secret, 32, NULL, 0, out, 32);
}

int jpake_digest(const uint8_t key[32], const uint8_t nonce[8], uint8_t out[32])
{
    return mbedtls_md_hmac(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), key, 32, nonce, 8, out);
}

static void put_app_id(uint8_t *cargo) { cargo[0] = cargo[1] = 0; } /* appInstanceId 0, LE */

int jpake_next(jpake_t *jp, enum req *req, uint8_t cargo[167], size_t *cargo_len)
{
    size_t olen = 0;
    int ret = 0, tries = 0;
    switch (jp->step) {
    case JP_1A:
        do { /* mbedTLS writes r at minimal length: rewrite until the round is 330 bytes */
            ret = mbedtls_ecjpake_write_round_one(&jp->ctx, jp->cli_r1, sizeof jp->cli_r1, &olen, jp->rng, jp->rng_ctx);
            if (ret == 0 && olen != 330)
                jp->write_retries++;
        } while (ret == 0 && olen != 330 && ++tries < WRITE_TRIES);
        if (ret || olen != 330)
            return -1;
        *req = REQ_JPAKE1A;
        put_app_id(cargo);
        memcpy(cargo + 2, jp->cli_r1, 165);
        *cargo_len = 167;
        return 0;
    case JP_1B:
        *req = REQ_JPAKE1B;
        put_app_id(cargo);
        memcpy(cargo + 2, jp->cli_r1 + 165, 165);
        *cargo_len = 167;
        return 0;
    case JP_2: {
        uint8_t r2[200];
        do {
            ret = mbedtls_ecjpake_write_round_two(&jp->ctx, r2, sizeof r2, &olen, jp->rng, jp->rng_ctx);
            if (ret == 0 && olen != 165)
                jp->write_retries++;
        } while (ret == 0 && olen != 165 && ++tries < WRITE_TRIES);
        if (ret || olen != 165)
            return -1;
        *req = REQ_JPAKE2;
        put_app_id(cargo);
        memcpy(cargo + 2, r2, 165);
        *cargo_len = 167;
        return 0;
    }
    case JP_3:
        *req = REQ_JPAKE3;
        put_app_id(cargo); /* challengeParam u16 0 */
        *cargo_len = 2;
        return 0;
    case JP_4:
        if (jp->rng(jp->rng_ctx, jp->cnonce4, 8))
            return -1;
        if (jpake_session_key(jp->secret, jp->nonce3, jp->session_key))
            return -1;
        *req = REQ_JPAKE4;
        put_app_id(cargo);
        memcpy(cargo + 2, jp->cnonce4, 8);
        memset(cargo + 10, 0, 8);
        if (jpake_digest(jp->session_key, jp->cnonce4, cargo + 18))
            return -1;
        *cargo_len = 50;
        return 0;
    default:
        return -1;
    }
}

static int fail(jpake_t *jp, int code)
{
    jp->step = JP_FAILED;
    return code;
}

int jpake_response(jpake_t *jp, uint8_t opcode, const uint8_t *cargo, size_t len)
{
    static const uint8_t want_op[] = {[JP_1A] = 0x21, [JP_1B] = 0x23, [JP_2] = 0x25, [JP_3] = 0x27, [JP_4] = 0x29};
    if (jp->step > JP_4 || opcode != want_op[jp->step] || len < 2)
        return fail(jp, JP_ERROR);
    const uint8_t *d = cargo + 2; /* skip appInstanceId */
    size_t dl = len - 2;

    switch (jp->step) {
    case JP_1A:
    case JP_1B:
        if (jp->srv_r1_len + dl > sizeof jp->srv_r1)
            return fail(jp, JP_ERROR);
        memcpy(jp->srv_r1 + jp->srv_r1_len, d, dl);
        jp->srv_r1_len += dl;
        if (jp->step == JP_1A) {
            jp->step = JP_1B;
            return JP_CONTINUE;
        }
        { /* hand mbedTLS the exact round: a short scalar may be framed short or zero-padded */
            int w = jpake_walk(jp->srv_r1, jp->srv_r1_len, 2);
            if (w < 0 || mbedtls_ecjpake_read_round_one(&jp->ctx, jp->srv_r1, (size_t)w))
                return fail(jp, JP_ERROR);
        }
        jp->step = JP_2;
        return JP_CONTINUE;
    case JP_2: {
        if (dl < 3)
            return fail(jp, JP_ERROR);
        int w = jpake_walk(d + 3, dl - 3, 1);
        size_t olen;
        if (w < 0 || mbedtls_ecjpake_read_round_two(&jp->ctx, d, (size_t)w + 3))
            return fail(jp, JP_ERROR);
        if (mbedtls_ecjpake_derive_secret(&jp->ctx, jp->secret, sizeof jp->secret, &olen, jp->rng, jp->rng_ctx) ||
            olen != 32)
            return fail(jp, JP_ERROR);
        jp->step = JP_3;
        return JP_CONTINUE;
    }
    case JP_3:
        if (dl < 8)
            return fail(jp, JP_ERROR);
        memcpy(jp->nonce3, d, 8);
        jp->step = JP_4;
        return JP_CONTINUE;
    case JP_4: {
        if (dl < 48)
            return fail(jp, JP_ERROR);
        uint8_t expect[32];
        if (jpake_digest(jp->session_key, d, expect)) /* serverNonce4 at d[0..8] */
            return fail(jp, JP_ERROR);
        uint8_t diff = 0;
        for (int i = 0; i < 32; i++)
            diff |= expect[i] ^ d[16 + i];
        if (diff)
            return fail(jp, JP_BAD_SECRET);
        jp->step = JP_DONE;
        return JP_OK;
    }
    default:
        return fail(jp, JP_ERROR);
    }
}
