/* EC-JPAKE login on mbedTLS 3.6 (report 2.5-2.7). Client side only. */
#pragma once
#include <stddef.h>
#include <stdint.h>

#include "mbedtls/ecjpake.h"
#include "proto.h"

typedef int (*rng_fn)(void *ctx, unsigned char *out, size_t len);

enum jp_step { JP_1A, JP_1B, JP_2, JP_3, JP_4, JP_DONE, JP_FAILED };

typedef struct {
    mbedtls_ecjpake_context ctx;
    enum jp_step step;
    rng_fn rng;
    void *rng_ctx;
    uint8_t cli_r1[330];
    uint8_t srv_r1[2 * 167];
    size_t srv_r1_len;
    uint8_t secret[32];
    uint8_t nonce3[8];
    uint8_t cnonce4[8];
    uint8_t session_key[32];
    int write_retries; /* short-scalar rewrites, for the log */
} jpake_t;

enum {
    JP_CONTINUE = 0, /* send jpake_next() */
    JP_OK = 1,       /* authenticated; jp->secret holds the derived secret */
    JP_BAD_SECRET = -1, /* step 4 HMAC mismatch: stored secret or code is wrong */
    JP_ERROR = -2,      /* malformed response or crypto failure */
};

/* Full pairing with the 6-digit code. Returns 0 or a negative mbedTLS error. */
int jpake_start_code(jpake_t *jp, const char code[6], rng_fn rng, void *rng_ctx);
/* Reconnect with a stored 32-byte secret: rounds 3 and 4 only. */
int jpake_start_secret(jpake_t *jp, const uint8_t secret[32], rng_fn rng, void *rng_ctx);
void jpake_free(jpake_t *jp);

/* Build the next request. Returns 0 and fills *req and cargo, or -1. */
int jpake_next(jpake_t *jp, enum req *req, uint8_t cargo[167], size_t *cargo_len);
/* Feed the response cargo for the request last built. */
int jpake_response(jpake_t *jp, uint8_t opcode, const uint8_t *cargo, size_t len);

/* Length of the KKP sequence at buf: [len][pt] [len][V] [len][r], repeated `count` times.
 * Returns the walked length, or -1 if it runs past `len`. Exposed for tests. */
int jpake_walk(const uint8_t *buf, size_t len, int count);

/* Session key and digests (report 2.5): exposed for vector tests. */
int jpake_session_key(const uint8_t secret[32], const uint8_t nonce3[8], uint8_t out[32]);
int jpake_digest(const uint8_t key[32], const uint8_t nonce[8], uint8_t out[32]);
