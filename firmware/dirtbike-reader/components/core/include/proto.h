/* Tandem t:slim X2 framing, read-only request allowlist and response parsers.
 * Spec: docs/dirtbike-reader-protocol.md sections 2.4, 3 and 6. Portable C, no ESP-IDF. */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* GATT characteristics of service 0000fdfb-... (report 2.2). */
enum chr {
    CHR_CURRENT_STATUS,   /* 7B83FFF6 */
    CHR_QUALIFYING_EVENTS,/* 7B83FFF7 */
    CHR_HISTORY_LOG,      /* 7B83FFF8: subscribe only */
    CHR_AUTHORIZATION,    /* 7B83FFF9 */
    CHR_CONTROL,          /* 7B83FFFC: subscribe only */
    CHR_CONTROL_STREAM,   /* 7B83FFFD: subscribe only */
    CHR_COUNT
};

/* The only requests this firmware can build (report section 6).
 * X(characteristic, wire opcode, cargo length, name) */
#define REQ_ALLOWLIST(X)                                  \
    X(AUTHORIZATION, 0x20, 167, JPAKE1A)                  \
    X(AUTHORIZATION, 0x22, 167, JPAKE1B)                  \
    X(AUTHORIZATION, 0x24, 167, JPAKE2)                   \
    X(AUTHORIZATION, 0x26, 2, JPAKE3)                     \
    X(AUTHORIZATION, 0x28, 50, JPAKE4)                    \
    X(CURRENT_STATUS, 0x20, 0, API_VERSION)               \
    X(CURRENT_STATUS, 0x22, 0, EGV)                       \
    X(CURRENT_STATUS, 0x36, 0, TIME_SINCE_RESET)          \
    X(CURRENT_STATUS, 0x38, 0, HOME_SCREEN)               \
    X(CURRENT_STATUS, 0x50, 0, CGM_STATUS)                \
    X(CURRENT_STATUS, 0x54, 0, PUMP_VERSION)              \
    X(CURRENT_STATUS, 0x6C, 0, IOB)

enum req {
#define X(c, op, len, name) REQ_##name,
    REQ_ALLOWLIST(X)
#undef X
    REQ_COUNT
};

typedef struct {
    enum chr chr;
    uint8_t opcode;
    uint8_t cargo_len;
    const char *name;
} req_info_t;

extern const req_info_t REQ_INFO[REQ_COUNT];

#define OP_ERROR_RESPONSE 0x4D /* 77, any characteristic */
#define PKT_MAX 20             /* 2-byte header + 18-byte chunk */
#define MSG_MAX (3 + 255 + 2)

typedef struct {
    uint8_t data[10][PKT_MAX]; /* largest request: 167 cargo -> 172 bytes -> 10 packets */
    uint8_t len[10];
    int count;
    enum chr chr;
} packets_t;

uint16_t crc16(const uint8_t *data, size_t len);

/* True only for an allowlisted (characteristic, opcode) pair. */
bool req_allowed(enum chr chr, uint8_t opcode);

/* Frame one allowlisted request. Returns 0, or -1 if req/cargo length is not allowed. */
int req_encode(enum req req, uint8_t txid, const uint8_t *cargo, size_t cargo_len, packets_t *out);

/* The QUALIFYING_EVENTS clear write: always 4 zero bytes, unframed. */
extern const uint8_t QE_CLEAR[4];

/* Reassembly of one characteristic's notifications (report 2.4). */
typedef struct {
    uint8_t buf[MSG_MAX];
    size_t len;
    uint8_t txid;
    bool active;
} reasm_t;

typedef struct {
    uint8_t opcode, txid, cargo_len;
    uint8_t cargo[255];
} msg_t;

enum { REASM_MORE = 0, REASM_DONE = 1, REASM_ERR = -1 };

void reasm_reset(reasm_t *r);
/* Feed one notification. REASM_DONE fills *out (CRC checked); REASM_ERR drops the buffer. */
int reasm_feed(reasm_t *r, const uint8_t *pkt, size_t n, msg_t *out);

/* Parsed responses. Each parser returns false if a field it needs is outside the cargo. */
typedef struct { uint32_t reading_time; uint16_t mgdl; uint8_t status; int8_t trend_rate; } egv_t;
enum { EGV_INVALID = 0, EGV_VALID = 1, EGV_LOW = 2, EGV_HIGH = 3, EGV_UNAVAILABLE = 4 };
typedef struct { uint32_t pump_time; uint32_t since_reset; } tsr_t;
typedef struct { uint8_t trend_icon; uint8_t alert_icon; } hsm_t;
typedef struct { uint8_t session_state; uint8_t tx_battery; } cgm_status_t;
typedef struct { uint16_t major, minor; } api_version_t;
typedef struct { uint32_t serial; } pump_version_t;
/* ControlIQIOBResponse: the IOB the pump shows, in milliunits, for its IOB type (0 Mudaliar, 1 Swan 6 h). */
typedef struct { uint32_t milliunits, remaining_s; uint8_t type; } iob_t;
typedef struct { uint8_t request_opcode, error_code; } error_resp_t;

bool parse_egv(const msg_t *m, egv_t *o);
bool parse_tsr(const msg_t *m, tsr_t *o);
bool parse_hsm(const msg_t *m, hsm_t *o);
bool parse_cgm_status(const msg_t *m, cgm_status_t *o);
bool parse_api_version(const msg_t *m, api_version_t *o);
bool parse_pump_version(const msg_t *m, pump_version_t *o);
bool parse_iob(const msg_t *m, iob_t *o);
bool parse_error(const msg_t *m, error_resp_t *o);

/* Qualifying event bits (report 3.1). */
#define QE_HOME_SCREEN_CHANGE 0x00000020u
#define QE_TIME_CHANGE 0x00000100u
#define QE_CGM_CHANGE 0x00008000u
#define QE_COMMS_SUSPENDED 0x00080000u
