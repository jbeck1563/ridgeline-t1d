#include "ble.h"

#include <stdio.h>
#include <string.h>

#include "battflash.h"
#include "board.h"
#ifdef BOARD_REVB
#include "revb.h"
#endif
#include "display.h"
#include "esp_bt.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_sleep.h"
#include "esp_system.h"
#include "esp_task_wdt.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "host/ble_hs.h"
#include "services/gatt/ble_svc_gatt.h"
#include "host/util/util.h"

/* NimBLE handles incoming notifications and indications in its GATT server: without it they are
 * dropped before any GAP event, and the pump's login replies never reach the session. */
#if !MYNEWT_VAL(BLE_GATTS) || !MYNEWT_VAL(BLE_ATT_SVR_NOTIFY)
#error "NimBLE GATT server is off: incoming notifications would be dropped (sdkconfig.defaults)"
#endif
/* The EC-JPAKE login runs on the main task and peaks at about 3.6 KB of stack (desk rig). */
_Static_assert(CONFIG_ESP_MAIN_TASK_STACK_SIZE >= 8192, "main task stack too small for the EC-JPAKE login");
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "policy.h"
#ifdef BOARD_REVB
#include "fuelgauge.h"
#endif
#include "power.h"
#include "render.h"
#include "session.h"
#include "stats.h"
#include "store.h"
#include "view.h"

static const char *TAG = "ride";

/* ---- GATT identities (report 2.2). The reader writes to three characteristics only. Like PumpX2
 * and TandemKit it also turns notifications on for HISTORY_LOG, CONTROL and CONTROL_STREAM, but
 * for those only the CCCD handle is kept: their value handles never reach S.h_val, so nothing
 * but the notification switch can be written to them. */
static const ble_uuid16_t SVC_UUID = BLE_UUID16_INIT(0xFDFB);
/* GATT service: the t:slim app turns Service Changed indications on (CCCD 0x0002) before any Tandem
 * notification (bench btsnoop 2026-12-22, fresh pairing), and PumpX2 subscribes to it too. */
static const ble_uuid16_t GATT_SVC_UUID = BLE_UUID16_INIT(BLE_GATT_SVC_UUID16);
#define TANDEM_UUID(b12) \
    BLE_UUID128_INIT(0xB9, 0x38, 0x48, 0xC2, 0xE2, 0xAA, 0x64, 0x80, 0x5C, 0x4E, 0x77, 0x9F, b12, 0xFF, 0x83, 0x7B)
static const ble_uuid128_t CHR_UUID[CHR_COUNT] = {
    [CHR_CURRENT_STATUS] = TANDEM_UUID(0xF6),
    [CHR_QUALIFYING_EVENTS] = TANDEM_UUID(0xF7),
    [CHR_AUTHORIZATION] = TANDEM_UUID(0xF9),
    [CHR_HISTORY_LOG] = TANDEM_UUID(0xF8),
    [CHR_CONTROL] = TANDEM_UUID(0xFC),
    [CHR_CONTROL_STREAM] = TANDEM_UUID(0xFD),
};
static bool used_chr(int c) { return c == CHR_CURRENT_STATUS || c == CHR_QUALIFYING_EVENTS || c == CHR_AUTHORIZATION; }

/* ---- events from the NimBLE host task to the supervisor ---- */
enum ev_type {
    EV_SYNC, EV_RESET, EV_ADV, EV_CONNECTED, EV_DISCONNECTED, EV_MTU, EV_ENC, EV_DISC_DONE,
    EV_WRITE_DONE, EV_NOTIFY, EV_DISC_END,
    EV_BUTTON, /* only wakes the loop, which reads the pin itself */
};
typedef struct {
    uint8_t type;
    int status;
    uint16_t conn, handle, len;
    ble_addr_t addr;
    uint8_t data[185];
} ev_t;

static QueueHandle_t evq;
static void post(const ev_t *e)
{
    if (xQueueSend(evq, e, e->type == EV_ADV ? 0 : pdMS_TO_TICKS(200)) != pdTRUE)
        ESP_LOGE(TAG, "event queue full, dropped type %d", e->type); /* step timeouts recover */
}
static void post_simple(uint8_t type, int status)
{
    ev_t e = {.type = type, .status = status};
    post(&e);
}

/* ---- state ---- */
enum st { ST_WAIT_SYNC, ST_IDLE, ST_BACKOFF, ST_SCAN, ST_CONNECTING, ST_MTU, ST_SECURE, ST_DISCOVER, ST_SUBSCRIBE,
          ST_AUTH, ST_READY, ST_TERMINATING };
static const char *const ST_NAME[] = {"WAIT_SYNC", "IDLE", "BACKOFF", "SCAN", "CONNECTING", "MTU", "SECURE",
                                      "DISCOVER", "SUBSCRIBE", "AUTH", "READY", "TERMINATING"};

static struct {
    enum st st;
    int64_t deadline;
    uint8_t own_addr_type;
    uint16_t conn;
    ble_addr_t target;
    pairing_t pair;
    bool have_secret;
    char code[7];
    bool have_code;
    bool fresh_bond_done; /* this code already got its fresh bond */
    /* discovery results (written by the host task before EV_DISC_DONE) */
    uint16_t svc_start, svc_end, h_val[CHR_COUNT], h_cccd[CHR_COUNT];
    uint8_t props[CHR_COUNT]; /* GATT properties: the CCCD value follows them (notify or indicate) */
    uint16_t sub_owner[CHR_COUNT]; /* subscribe-only characteristics: value handle, to map the CCCD only */
    uint16_t chr_vals[24]; /* every characteristic value handle in the service, to map CCCDs */
    int n_chr;
    uint16_t sc_val, sc_cccd; /* Service Changed value and CCCD handles, 0 if the pump has none */
    bool sc_sent;
    int subscribe_next;
    /* writes, one in flight */
    struct { uint16_t h; uint8_t len; bool cmd; uint8_t d[PKT_MAX]; } txq[24];
    bool tx_retry; /* a Write Command found no controller buffer: retry on the next loop */
    int tx_head, tx_n;
    bool tx_busy;
    /* session and supervision */
    session_t sess;
    bool sess_active;
    pump_data_t pump;
    uint32_t logged_egv_time; /* last reading written to the serial log */
    int64_t logged_iob_ms;    /* last IOB written to the serial log */
    int attempt, auth_fail_consec;
    int secret_rejects; /* logins that rejected the stored secret since the last good one (W9) */
    bool bond_retry_done;
    ratelim_t pair_attempts;
    enum link_problem problem;
    const char *pairing_step;
    int64_t backoff_extra_ms;
    int64_t not_ready_since, last_seen, last_stack_reset;
    bool link_up;
    int64_t link_down_since;
} S;

static int64_t now_ms(void) { return esp_timer_get_time() / 1000; }

/* A full-screen message on the way to a restart or deep sleep. display_message() can block for
 * a cold full refresh plus a retry (up to 25 s), longer than the 10 s task watchdog this task
 * is subscribed to, so leave the watchdog first (moonshot W15). Never returns to riding. */
static void stop_screen(const char *title, const char *line2, const char *line3)
{
    esp_task_wdt_delete(NULL);
    display_message(title, line2, line3);
}

static void set_state(enum st st, int64_t deadline)
{
    if (st != S.st)
        ESP_LOGI(TAG, "%s -> %s", ST_NAME[S.st], ST_NAME[st]);
    S.st = st;
    S.deadline = deadline;
}

/* ---- host task callbacks (NimBLE context: copy and post only) ---- */
static int gap_cb(struct ble_gap_event *event, void *arg);

static void on_sync(void)
{
    ble_hs_util_ensure_addr(0);
    { /* static random identity, the public address with its top bits set: the same every boot */
        uint8_t rnd[6];
        if (ble_hs_id_copy_addr(BLE_ADDR_PUBLIC, rnd, NULL) == 0) {
            rnd[5] |= 0xc0;
            if (ble_hs_id_set_rnd(rnd))
                ESP_LOGW(TAG, "static random address not set");
        }
    }
    ble_hs_id_infer_auto(0, &S.own_addr_type);
    post_simple(EV_SYNC, 0);
}
static void on_reset(int reason)
{
    ESP_LOGE(TAG, "NimBLE host reset, reason %d", reason);
    post_simple(EV_RESET, reason);
}

static bool adv_matches(const struct ble_gap_disc_desc *d)
{
    if (S.have_secret) /* paired: only the stored pump, never a stranger's */
        return ble_addr_cmp(&d->addr, &S.target) == 0;
    struct ble_hs_adv_fields f;
    if (ble_hs_adv_parse_fields(&f, d->data, d->length_data))
        return false;
    for (int i = 0; i < f.num_uuids16; i++)
        if (ble_uuid_u16(&f.uuids16[i].u) == 0xFDFB)
            return true;
    return f.name && f.name_len >= 8 && memcmp(f.name, "tslim X2", 8) == 0;
}

static int gap_cb(struct ble_gap_event *event, void *arg)
{
    (void)arg;
    ev_t e = {0};
    struct ble_gap_conn_desc desc;
    switch (event->type) {
    case BLE_GAP_EVENT_DISC:
        if (adv_matches(&event->disc)) {
            struct ble_hs_adv_fields f;
            e.type = EV_ADV;
            e.addr = event->disc.addr;
            if (ble_hs_adv_parse_fields(&f, event->disc.data, event->disc.length_data) == 0 && f.mfg_data) {
                e.len = f.mfg_data_len < 8 ? f.mfg_data_len : 8; /* company id + pump ready state */
                memcpy(e.data, f.mfg_data, e.len);
            }
            post(&e);
        }
        return 0;
    case BLE_GAP_EVENT_DISC_COMPLETE:
        post_simple(EV_DISC_END, 0);
        return 0;
    case BLE_GAP_EVENT_CONNECT:
        e.type = EV_CONNECTED;
        e.status = event->connect.status;
        e.conn = event->connect.conn_handle;
        post(&e);
        return 0;
    case BLE_GAP_EVENT_DISCONNECT:
        e.type = EV_DISCONNECTED;
        e.status = event->disconnect.reason;
        e.conn = event->disconnect.conn.conn_handle;
        post(&e);
        return 0;
    case BLE_GAP_EVENT_ENC_CHANGE:
        e.type = EV_ENC;
        e.status = event->enc_change.status;
        e.conn = event->enc_change.conn_handle;
        post(&e);
        return 0;
    case BLE_GAP_EVENT_PASSKEY_ACTION: /* the pump asks for an SMP method beyond Just Works */
        ESP_LOGW(TAG, "smp: pump asks for passkey action %d", event->passkey.params.action);
        return 0;
    case BLE_GAP_EVENT_PARING_COMPLETE:
        ESP_LOGI(TAG, "smp: pairing complete, status %d", event->pairing_complete.status);
        return 0;
    case BLE_GAP_EVENT_IDENTITY_RESOLVED:
        ESP_LOGI(TAG, "smp: pump identity resolved");
        return 0;
    case BLE_GAP_EVENT_NOTIFY_RX: {
        uint16_t n = OS_MBUF_PKTLEN(event->notify_rx.om);
        if (n > sizeof e.data)
            n = sizeof e.data;
        e.type = EV_NOTIFY;
        e.status = event->notify_rx.indication;
        e.handle = event->notify_rx.attr_handle;
        e.len = n;
        os_mbuf_copydata(event->notify_rx.om, 0, n, e.data);
        post(&e);
        return 0;
    }
    case BLE_GAP_EVENT_CONN_UPDATE: /* report 4: log every parameter change */
        if (ble_gap_conn_find(event->conn_update.conn_handle, &desc) == 0)
            ESP_LOGI(TAG, "conn params: status %d interval %u latency %u timeout %u", event->conn_update.status,
                     desc.conn_itvl, desc.conn_latency, desc.supervision_timeout);
        return 0;
    case BLE_GAP_EVENT_CONN_UPDATE_REQ:
    case BLE_GAP_EVENT_L2CAP_UPDATE_REQ:
        ESP_LOGI(TAG, "pump requests interval %u-%u latency %u timeout %u", event->conn_update_req.peer_params->itvl_min,
                 event->conn_update_req.peer_params->itvl_max, event->conn_update_req.peer_params->latency,
                 event->conn_update_req.peer_params->supervision_timeout);
        return 0; /* accept */
    case BLE_GAP_EVENT_MTU:
        ESP_LOGI(TAG, "MTU %u", event->mtu.value);
        return 0;
    case BLE_GAP_EVENT_DATA_LEN_CHG:
        ESP_LOGD(TAG, "data length: tx %u octets %u us, rx %u octets %u us", event->data_len_chg.max_tx_octets,
                 event->data_len_chg.max_tx_time, event->data_len_chg.max_rx_octets, event->data_len_chg.max_rx_time);
        return 0;
    case BLE_GAP_EVENT_REPEAT_PAIRING: /* the pump lost our bond: forget ours and re-bond */
        if (ble_gap_conn_find(event->repeat_pairing.conn_handle, &desc) == 0)
            ble_store_util_delete_peer(&desc.peer_id_addr);
        ESP_LOGW(TAG, "repeat pairing: old bond deleted");
        return BLE_GAP_REPEAT_PAIRING_RETRY;
    default:
        return 0;
    }
}

static int mtu_cb(uint16_t conn, const struct ble_gatt_error *err, uint16_t mtu, void *arg)
{
    (void)conn, (void)arg, (void)mtu;
    post_simple(EV_MTU, err->status);
    return 0;
}

static int dsc_cb(uint16_t conn, const struct ble_gatt_error *err, uint16_t chr_val, const struct ble_gatt_dsc *dsc,
                  void *arg)
{
    (void)conn, (void)arg;
    if (err->status == BLE_HS_EDONE) {
        post_simple(EV_DISC_DONE, 0);
        return 0;
    }
    if (err->status) {
        post_simple(EV_DISC_DONE, err->status);
        return 0;
    }
    (void)chr_val; /* disc_all_dscs over the service passes the range start here, not the owner */
    if (ble_uuid_u16(&dsc->uuid.u) != BLE_GATT_DSC_CLT_CFG_UUID16)
        return 0;
    uint16_t owner = 0; /* a descriptor belongs to the nearest characteristic value before it */
    for (int i = 0; i < S.n_chr; i++)
        if (S.chr_vals[i] < dsc->handle && S.chr_vals[i] > owner)
            owner = S.chr_vals[i];
    for (int c = 0; c < CHR_COUNT; c++)
        if (owner && (used_chr(c) ? S.h_val[c] : S.sub_owner[c]) == owner)
            S.h_cccd[c] = dsc->handle;
    return 0;
}

static int chr_cb(uint16_t conn, const struct ble_gatt_error *err, const struct ble_gatt_chr *chr, void *arg)
{
    (void)arg;
    if (err->status == BLE_HS_EDONE) {
        if (ble_gattc_disc_all_dscs(conn, S.svc_start, S.svc_end, dsc_cb, NULL))
            post_simple(EV_DISC_DONE, BLE_HS_EUNKNOWN);
        return 0;
    }
    if (err->status) {
        post_simple(EV_DISC_DONE, err->status);
        return 0;
    }
    if (S.n_chr < (int)(sizeof S.chr_vals / sizeof S.chr_vals[0]))
        S.chr_vals[S.n_chr++] = chr->val_handle;
    char u[BLE_UUID_STR_LEN];
    ESP_LOGD(TAG, "chr %s value handle %u properties 0x%02x", ble_uuid_to_str(&chr->uuid.u, u), chr->val_handle,
             chr->properties);
    for (int c = 0; c < CHR_COUNT; c++)
        if (ble_uuid_cmp(&chr->uuid.u, &CHR_UUID[c].u) == 0) {
            if (used_chr(c))
                S.h_val[c] = chr->val_handle;
            else
                S.sub_owner[c] = chr->val_handle;
            S.props[c] = chr->properties;
        }
    return 0;
}

static int svc_cb(uint16_t conn, const struct ble_gatt_error *err, const struct ble_gatt_svc *svc, void *arg)
{
    (void)arg;
    if (err->status == 0) {
        S.svc_start = svc->start_handle;
        S.svc_end = svc->end_handle;
        return 0;
    }
    if (err->status == BLE_HS_EDONE && S.svc_start) {
        if (ble_gattc_disc_all_chrs(conn, S.svc_start, S.svc_end, chr_cb, NULL))
            post_simple(EV_DISC_DONE, BLE_HS_EUNKNOWN);
        return 0;
    }
    post_simple(EV_DISC_DONE, err->status ? err->status : BLE_HS_ENOENT);
    return 0;
}

/* Service Changed lookup, before the Tandem service. Optional: any miss goes straight on. */
static void disc_tandem(uint16_t conn)
{
    S.svc_start = S.svc_end = 0;
    S.n_chr = 0;
    if (ble_gattc_disc_svc_by_uuid(conn, &SVC_UUID.u, svc_cb, NULL))
        post_simple(EV_DISC_DONE, BLE_HS_EUNKNOWN);
}

static int gdsc_cb(uint16_t conn, const struct ble_gatt_error *err, uint16_t chr_val, const struct ble_gatt_dsc *dsc,
                   void *arg)
{
    (void)chr_val, (void)arg;
    if (err->status) {
        disc_tandem(conn);
        return 0;
    }
    uint16_t owner = 0;
    for (int i = 0; i < S.n_chr; i++)
        if (S.chr_vals[i] < dsc->handle && S.chr_vals[i] > owner)
            owner = S.chr_vals[i];
    if (ble_uuid_u16(&dsc->uuid.u) == BLE_GATT_DSC_CLT_CFG_UUID16 && owner && owner == S.sc_val)
        S.sc_cccd = dsc->handle;
    return 0;
}

static int gchr_cb(uint16_t conn, const struct ble_gatt_error *err, const struct ble_gatt_chr *chr, void *arg)
{
    (void)arg;
    if (err->status == BLE_HS_EDONE && S.sc_val) {
        if (ble_gattc_disc_all_dscs(conn, S.svc_start, S.svc_end, gdsc_cb, NULL))
            disc_tandem(conn);
        return 0;
    }
    if (err->status) {
        disc_tandem(conn);
        return 0;
    }
    if (S.n_chr < (int)(sizeof S.chr_vals / sizeof S.chr_vals[0]))
        S.chr_vals[S.n_chr++] = chr->val_handle;
    if (ble_uuid_u16(&chr->uuid.u) == BLE_SVC_GATT_CHR_SERVICE_CHANGED_UUID16 &&
        (chr->properties & BLE_GATT_CHR_PROP_INDICATE))
        S.sc_val = chr->val_handle;
    return 0;
}

static int gsvc_cb(uint16_t conn, const struct ble_gatt_error *err, const struct ble_gatt_svc *svc, void *arg)
{
    (void)arg;
    if (err->status == 0) {
        S.svc_start = svc->start_handle;
        S.svc_end = svc->end_handle;
        return 0;
    }
    if (err->status == BLE_HS_EDONE && S.svc_start) {
        if (ble_gattc_disc_all_chrs(conn, S.svc_start, S.svc_end, gchr_cb, NULL))
            disc_tandem(conn);
        return 0;
    }
    disc_tandem(conn);
    return 0;
}

static int write_cb(uint16_t conn, const struct ble_gatt_error *err, struct ble_gatt_attr *attr, void *arg)
{
    (void)conn, (void)arg;
    ev_t e = {.type = EV_WRITE_DONE, .status = err->status, .handle = attr ? attr->handle : err->att_handle};
    post(&e);
    return 0;
}

static void host_task(void *arg)
{
    (void)arg;
    nimble_port_run(); /* returns only after nimble_port_stop() */
    nimble_port_freertos_deinit();
}

static void stack_start(void)
{
    ESP_ERROR_CHECK(nimble_port_init());
    ble_hs_cfg.sync_cb = on_sync;
    ble_hs_cfg.reset_cb = on_reset;
    ble_hs_cfg.store_status_cb = ble_store_util_status_rr;
    ble_hs_cfg.sm_io_cap = BLE_HS_IO_NO_INPUT_OUTPUT; /* report 11 item 1: method unverified, Just Works first */
    ble_hs_cfg.sm_bonding = 1;
    ble_hs_cfg.sm_sc = 1;
    ble_hs_cfg.sm_mitm = 0;
    ble_hs_cfg.sm_our_key_dist = BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;
    ble_hs_cfg.sm_their_key_dist = BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;
    extern void ble_store_config_init(void);
    ble_store_config_init();
    nimble_port_freertos_init(host_task);
}

static void stack_restart(void)
{
    ESP_LOGW(TAG, "BLE stack deinit/reinit");
    if (nimble_port_stop() != 0) { /* a live host cannot be re-initialised: restart cleanly */
        stop_screen("NO DATA", "RESTARTING", NULL);
        esp_restart();
    }
    nimble_port_deinit();
    xQueueReset(evq);
    set_state(ST_WAIT_SYNC, now_ms() + SYNC_TIMEOUT_MS);
    stack_start();
}

/* ---- writes: one ATT write in flight ---- */
static void tx_kick(void)
{
    if (S.tx_busy || !S.tx_n)
        return;
    typeof(S.txq[0]) *it = &S.txq[S.tx_head];
    S.tx_head = (S.tx_head + 1) % 24;
    S.tx_n--;
    if (S.st != ST_READY) /* setup and login: every write is logged (header bytes only, never cargo) */
        ESP_LOGD(TAG, "write h %u len %u hdr %02x %02x", it->h, it->len, it->d[0], it->len > 1 ? it->d[1] : 0);
    if (it->cmd) { /* Tandem messages: ATT Write Command, as the official t:connect app sends them */
        int rc = ble_gattc_write_no_rsp_flat(S.conn, it->h, it->d, it->len);
        if (rc == BLE_HS_ENOMEM) { /* put it back; the supervisor loop tries again */
            S.tx_head = (S.tx_head + 23) % 24;
            S.tx_n++;
            S.tx_retry = true;
            return;
        }
        S.tx_busy = true;
        ev_t e = {.type = EV_WRITE_DONE, .status = rc, .handle = it->h};
        post(&e);
        return;
    }
    if (ble_gattc_write_flat(S.conn, it->h, it->d, it->len, write_cb, NULL) == 0)
        S.tx_busy = true;
    else
        post_simple(EV_WRITE_DONE, BLE_HS_EUNKNOWN);
}

static int tx_push(uint16_t h, const uint8_t *d, size_t n, bool cmd)
{
    if (!h || S.tx_n >= 24 || n > PKT_MAX)
        return -1;
    typeof(S.txq[0]) *it = &S.txq[(S.tx_head + S.tx_n) % 24];
    it->h = h;
    it->len = (uint8_t)n;
    it->cmd = cmd;
    memcpy(it->d, d, n);
    S.tx_n++;
    tx_kick();
    return 0;
}

/* The only write paths of the riding firmware (report section 6). */
static int io_write(void *u, const packets_t *p)
{
    (void)u;
    if (p->chr != CHR_CURRENT_STATUS && p->chr != CHR_AUTHORIZATION)
        abort(); /* unreachable: req_encode only builds these */
    for (int i = 0; i < p->count; i++)
        if (tx_push(S.h_val[p->chr], p->data[i], p->len[i], true))
            return -1;
    return 0;
}
static int io_qe_clear(void *u)
{
    (void)u;
    return tx_push(S.h_val[CHR_QUALIFYING_EVENTS], QE_CLEAR, sizeof QE_CLEAR, true);
}
static void io_log(void *u, const char *msg)
{
    (void)u;
    ESP_LOGW(TAG, "session: %s", msg);
}
static int io_rng(void *u, unsigned char *out, size_t n)
{
    (void)u;
    esp_fill_random(out, n);
    return 0;
}

/* ---- supervisor ---- */
/* Every client this pump answers (the t:slim app, and controlX2 on API 4.0) connects from a
 * resolvable private address; the reader used its public one and was never answered. Connect as
 * "RPA, else our static random address", identity the static random one: the controller makes an
 * RPA from our IRK only for a peer on its resolving list, so put the pump there first (identity
 * address, no peer IRK; a bonded pump is there already, restored from the store, and the add then
 * fails with 0x12). Either way the pump never sees the public address. */
static uint8_t connect_addr_type(const ble_addr_t *peer)
{
    extern int ble_hs_pvcy_add_entry(const uint8_t *addr, uint8_t addr_type, const uint8_t *irk); /* NimBLE, private header */
    static const uint8_t no_irk[16];
    int rc = ble_hs_pvcy_add_entry(peer->val, peer->type, no_irk);
    if (rc && rc != BLE_HS_HCI_ERR(BLE_ERR_INV_HCI_CMD_PARMS))
        ESP_LOGW(TAG, "rpa: resolving list add %d", rc);
    return BLE_OWN_ADDR_RPA_RANDOM_DEFAULT;
}

static void start_scan(int64_t now)
{
    struct ble_gap_disc_params p = {.itvl = 160, .window = 48, .passive = 1}; /* 100 ms / 30 ms: low duty */
    int rc = ble_gap_disc(S.own_addr_type, BLE_HS_FOREVER, &p, gap_cb, NULL);
    if (rc && rc != BLE_HS_EALREADY) {
        ESP_LOGE(TAG, "scan start failed %d", rc);
        set_state(ST_BACKOFF, now + 1000);
        return;
    }
    set_state(ST_SCAN, 0);
}

static void link_lost(int64_t now)
{
    if (S.sess_active) {
        session_end(&S.sess);
        S.sess_active = false;
        power_boost(false);
    }
    S.tx_n = 0;
    S.tx_busy = false;
    S.tx_retry = false;
    S.conn = BLE_HS_CONN_HANDLE_NONE;
    if (S.link_up) {
        S.link_up = false;
        S.link_down_since = now;
    }
    if (S.st == ST_AUTH || S.st == ST_SECURE || S.st == ST_SUBSCRIBE)
        S.auth_fail_consec++;
    if (S.have_secret && S.auth_fail_consec >= AUTH_FAIL_PROBLEM && S.problem == LP_NONE)
        S.problem = LP_PAIRING_PROBLEM;
    if (S.not_ready_since == 0)
        S.not_ready_since = now;
    if (!S.have_secret && !S.have_code) {
        set_state(ST_IDLE, 0);
        return;
    }
    int64_t wait = backoff_ms(S.attempt++) + S.backoff_extra_ms;
    S.backoff_extra_ms = 0;
    set_state(ST_BACKOFF, now + wait);
}

/* Tear the link down; a timeout always ends here (no state can sit forever). */
static void teardown(int64_t now, const char *why)
{
    ESP_LOGW(TAG, "teardown in %s: %s", ST_NAME[S.st], why);
    if (S.conn != BLE_HS_CONN_HANDLE_NONE && ble_gap_terminate(S.conn, BLE_ERR_REM_USER_CONN_TERM) == 0) {
        set_state(ST_TERMINATING, now + 3000);
        return;
    }
    if (S.st == ST_CONNECTING)
        ble_gap_conn_cancel();
    link_lost(now);
}

static void begin_session(int64_t now)
{
    session_io_t io = {io_write, io_qe_clear, io_log, NULL, io_rng, NULL};
    /* 240 MHz for every login, not only code pairing: rounds 3 and 4 at 40-80 MHz are unmeasured
     * against the 5 s step timeout (moonshot section 3, BLE), and a fast reconnect is worth a few
     * seconds of current. Released at on_ready or on link loss. */
    power_boost(true);
    if (session_start(&S.sess, &io, &S.pump, S.have_code ? S.code : NULL, S.have_secret ? S.pair.secret : NULL, now)) {
        session_end(&S.sess);
        power_boost(false);
        teardown(now, "session start failed");
        return;
    }
    S.sess_active = true;
    set_state(ST_AUTH, 0);
}

/* CCCD value for a characteristic's properties: notifications when it has them, else indications. */
static uint16_t cccd_value(uint8_t props)
{
    if (props & BLE_GATT_CHR_PROP_NOTIFY)
        return 0x0001;
    return props & BLE_GATT_CHR_PROP_INDICATE ? 0x0002 : 0;
}

static void subscribe_next(int64_t now)
{
    /* Every notifying characteristic, in handle order, as the t:slim app does on this pump (bench
     * btsnoop 2026-12-22) and PumpX2/TandemKit do. HISTORY_LOG and CONTROL* are optional (older
     * firmware lacks CONTROL*) and skipped when the pump has no CCCD; the others were required at
     * discovery. */
    static const int order[] = {CHR_CURRENT_STATUS, CHR_QUALIFYING_EVENTS, CHR_HISTORY_LOG,
                                CHR_AUTHORIZATION, CHR_CONTROL, CHR_CONTROL_STREAM};
    if (S.sc_cccd && !S.sc_sent) {
        static const uint8_t ind[2] = {0x02, 0x00};
        S.sc_sent = true;
        ESP_LOGD(TAG, "subscribe service changed: cccd %u = 0x0002", S.sc_cccd);
        if (tx_push(S.sc_cccd, ind, 2, false))
            teardown(now, "subscribe failed");
        return;
    }
    while (S.subscribe_next < 6 && !S.h_cccd[order[S.subscribe_next]])
        S.subscribe_next++;
    if (S.subscribe_next >= 6) {
        begin_session(now);
        return;
    }
    int c = order[S.subscribe_next++];
    uint16_t v = cccd_value(S.props[c]);
    uint8_t on[2] = {(uint8_t)v, (uint8_t)(v >> 8)};
    ESP_LOGD(TAG, "subscribe chr %d: cccd %u = 0x%04x", c, S.h_cccd[c], v);
    if (!v || tx_push(S.h_cccd[c], on, 2, false))
        teardown(now, "subscribe failed");
}

static void forget_secret(void)
{
    S.have_secret = false;
    memset(S.pair.secret, 0, sizeof S.pair.secret);
    store_forget(false);
}

static void on_session_result(enum sess_result r, int64_t now)
{
    switch (r) {
    case SESS_RUN:
        return;
    case SESS_PAIRED: { /* store once, right after pairing (report 7.4) */
        struct ble_gap_conn_desc d;
        memcpy(S.pair.secret, S.sess.jp.secret, 32);
        S.pair.addr_type = S.target.type;
        memcpy(S.pair.addr, S.target.val, 6);
        if (ble_gap_conn_find(S.conn, &d) == 0)
            ESP_LOGI(TAG, "paired with %02x:%02x:%02x:%02x:%02x:%02x (id type %d)", d.peer_id_addr.val[5],
                     d.peer_id_addr.val[4], d.peer_id_addr.val[3], d.peer_id_addr.val[2], d.peer_id_addr.val[1],
                     d.peer_id_addr.val[0], d.peer_id_addr.type);
        if (!store_save_pairing(&S.pair)) /* works until power-off; then pair again */
            S.problem = LP_PAIRING_PROBLEM;
        S.have_secret = true;
        S.have_code = false;
        memset(S.code, 0, sizeof S.code);
        S.pairing_step = "PAIRED";
        power_boost(false);
        return;
    }
    case SESS_DROP_BAD_SECRET:
        if (S.have_code) { /* the code was wrong or expired */
            S.have_code = false;
            S.problem = LP_PAIRING_FAILED;
        } else if (secret_should_erase(++S.secret_rejects)) {
            forget_secret();
            S.problem = LP_PAIR_AGAIN;
        } else { /* W9: maybe a pump reboot; keep the secret, retry slowly (controlX2#159 limits) */
            ESP_LOGW(TAG, "stored secret rejected (%d of %d): retry in %d min", S.secret_rejects,
                     SECRET_REJECTS_MAX, SECRET_RETRY_MS / 60000);
            S.problem = LP_PAIR_AGAIN;
            S.backoff_extra_ms = SECRET_RETRY_MS;
        }
        S.pairing_step = NULL;
        teardown(now, "authentication rejected");
        return;
    case SESS_DROP_OTHER_APP:
        S.problem = LP_OTHER_APP;
        S.backoff_extra_ms = OTHER_APP_BACKOFF_MS;
        teardown(now, "another app is connected");
        return;
    default:
        teardown(now, r == SESS_DROP_TIMEOUT ? "no reply" : "protocol error");
        return;
    }
}

static void on_ready(int64_t now)
{
    set_state(ST_READY, 0);
    S.link_up = true;
    S.attempt = 0;
    S.auth_fail_consec = 0;
    S.secret_rejects = 0;
    S.not_ready_since = 0;
    S.bond_retry_done = false;
    S.problem = LP_NONE; /* authenticated: whatever went wrong before is over */
    power_boost(false);
    ESP_LOGI(TAG, "link up: tx power level %d (11 = +9 dBm)", (int)esp_ble_tx_power_get(ESP_BLE_PWR_TYPE_DEFAULT));
    /* Steady riding: 50-100 ms interval, latency 0, 6 s supervision (report 5.2). A refusal is harmless. */
    struct ble_gap_upd_params up = {.itvl_min = 40, .itvl_max = 80, .latency = 0, .supervision_timeout = 600};
    int rc = ble_gap_update_params(S.conn, &up);
    if (rc)
        ESP_LOGW(TAG, "conn param update request: %d", rc);
    (void)now;
}

/* One serial line per new reading, for whoever reads the log:
 *   reading: glucose <mg/dL> mg/dL status <EGV status> pump time <s since 2008> age <s, -1 if no clock>
 *   reading: iob <units> U type <0 Mudaliar, 1 Swan 6 h> remaining <s> pump time <s since 2008> */
static void log_readings(int64_t now)
{
    const pump_data_t *p = &S.pump;
    int64_t pn = pump_now(p, now);
    if (p->have_egv && p->egv.reading_time != S.logged_egv_time) {
        S.logged_egv_time = p->egv.reading_time;
        int64_t age = pn - (int64_t)p->egv.reading_time; /* the clock estimate can trail a new reading by 1 s */
        ESP_LOGI(TAG, "reading: glucose %u mg/dL status %u pump time %u age %lld s", p->egv.mgdl, p->egv.status,
                 (unsigned)p->egv.reading_time, pn < 0 ? -1LL : (long long)(age < 0 ? 0 : age));
    }
    if (p->have_iob && p->iob_mono_ms != S.logged_iob_ms) {
        S.logged_iob_ms = p->iob_mono_ms;
        ESP_LOGI(TAG, "reading: iob %u.%03u U type %u remaining %u s pump time %lld", (unsigned)(p->iob.milliunits / 1000),
                 (unsigned)(p->iob.milliunits % 1000), p->iob.type, (unsigned)p->iob.remaining_s, (long long)pn);
    }
}

static void handle(const ev_t *e, int64_t now)
{
    switch (e->type) {
    case EV_SYNC:
        if (S.st == ST_WAIT_SYNC)
            set_state(S.have_secret || S.have_code ? ST_BACKOFF : ST_IDLE, now);
        return;
    case EV_RESET:
        link_lost(now);
        set_state(ST_WAIT_SYNC, now + SYNC_TIMEOUT_MS);
        return;
    case EV_ADV:
        S.last_seen = now;
        if (S.st != ST_SCAN)
            return;
        if (S.have_code && !S.have_secret && !ratelim_take(&S.pair_attempts, now, PAIR_ATTEMPTS_MAX, PAIR_WINDOW_MS)) {
            S.have_code = false; /* report 2.7 / 10 #13: 3 pairing attempts, then stop */
            S.problem = LP_PAIRING_FAILED;
            S.pairing_step = NULL;
            ble_gap_disc_cancel();
            set_state(ST_IDLE, 0);
            return;
        }
        if (S.have_secret && ble_addr_cmp(&e->addr, &S.target) != 0)
            return; /* paired: only the stored pump (the host-task filter is the first check) */
        ble_gap_disc_cancel();
        S.target = e->addr;
        {
            /* Pairing and status bursts: 15-30 ms interval, 6 s supervision (report 5.2). */
            struct ble_gap_conn_params cp = {.scan_itvl = 0x10, .scan_window = 0x10, .itvl_min = 12, .itvl_max = 24,
                                             .latency = 0, .supervision_timeout = 600};
            int rc = ble_gap_connect(connect_addr_type(&S.target), &S.target, CONNECT_TIMEOUT_MS, &cp, gap_cb, NULL);
            if (rc) {
                ESP_LOGW(TAG, "connect: %d", rc);
                link_lost(now);
                return;
            }
        }
        if (e->len)
            ESP_LOGD(TAG, "pump advert manufacturer data (%u): %02x %02x %02x %02x %02x %02x", e->len, e->data[0],
                     e->data[1], e->data[2], e->data[3], e->data[4], e->data[5]);
        if (S.have_code)
            S.pairing_step = "CONNECTING";
        set_state(ST_CONNECTING, now + CONNECT_TIMEOUT_MS + 1000);
        return;
    case EV_DISC_END:
        if (S.st == ST_SCAN)
            start_scan(now);
        return;
    case EV_CONNECTED:
        if (S.st != ST_CONNECTING) {
            if (!e->status) /* connected after we gave up: close it, never leave it unmanaged */
                ble_gap_terminate(e->conn, BLE_ERR_REM_USER_CONN_TERM);
            return;
        }
        if (e->status) {
            ESP_LOGW(TAG, "connect failed %d", e->status);
            link_lost(now);
            return;
        }
        S.conn = e->conn;
        memset(S.h_val, 0, sizeof S.h_val);
        memset(S.h_cccd, 0, sizeof S.h_cccd);
        memset(S.props, 0, sizeof S.props);
        memset(S.sub_owner, 0, sizeof S.sub_owner);
        S.svc_start = S.svc_end = 0;
        S.n_chr = 0;
        S.sc_val = S.sc_cccd = 0;
        S.sc_sent = false;
        {
            struct ble_gap_conn_desc d;
            if (ble_gap_conn_find(S.conn, &d) == 0)
                ESP_LOGI(TAG, "connected from %s %02x:%02x:%02x:%02x:%02x:%02x, interval %u x 1.25 ms",
                         (d.our_ota_addr.val[5] & 0xc0) == 0x40 ? "RPA" : d.our_ota_addr.type ? "random" : "public",
                         d.our_ota_addr.val[5], d.our_ota_addr.val[4], d.our_ota_addr.val[3], d.our_ota_addr.val[2],
                         d.our_ota_addr.val[1], d.our_ota_addr.val[0], d.conn_itvl);
        }
        /* Android, under the t:slim app and PumpX2, raises the link to 251-byte packets on every
         * connection, so the pump's 177-byte login replies go out in one packet, not seven. */
        if (ble_gap_set_data_len(S.conn, 251, 2120))
            ESP_LOGW(TAG, "data length update not started");
        if (S.have_code && !S.fresh_bond_done) {
            /* A new code gets a new Bluetooth bond, as the t:slim app made in the full capture;
             * the pump keeps its old key for us, and accepted a fresh pairing from the phone. */
            struct ble_gap_conn_desc d;
            struct ble_store_key_sec k = {0};
            struct ble_store_value_sec v;
            S.fresh_bond_done = true;
            if (ble_gap_conn_find(S.conn, &d) == 0) {
                k.peer_addr = d.peer_id_addr;
                bool had = ble_store_read_peer_sec(&k, &v) == 0;
                ESP_LOGI(TAG, "new code: %s", had ? "deleting the old bond, pairing afresh" : "no old bond");
                if (had)
                    ble_store_util_delete_peer(&d.peer_id_addr);
            }
        }
        /* Encrypt first, then MTU: every t:slim app and t:connect capture of this pump exchanges the
         * MTU only on the encrypted link, and PumpX2 asks for it after discovery. */
        if (S.have_code)
            S.pairing_step = "BONDING";
        if (ble_gap_security_initiate(S.conn))
            teardown(now, "security initiate");
        else
            set_state(ST_SECURE, now + STEP_TIMEOUT_MS * 3); /* bonding includes key generation */
        return;
    case EV_MTU:
        if (S.st != ST_MTU)
            return;
        if (e->status) { /* PumpX2: an MTU error means the pump is not accepting connections */
            teardown(now, "mtu refused");
            return;
        }
        if (ble_gattc_disc_svc_by_uuid(S.conn, &GATT_SVC_UUID.u, gsvc_cb, NULL))
            teardown(now, "discovery");
        else
            set_state(ST_DISCOVER, now + STEP_TIMEOUT_MS);
        return;
    case EV_ENC:
        if (S.st != ST_SECURE)
            return;
        if (e->status) {
            ESP_LOGW(TAG, "encryption failed %d", e->status);
            if (e->status == BLE_HS_ERR_HCI_BASE + BLE_ERR_PINKEY_MISSING) {
                struct ble_gap_conn_desc d; /* bond loss (report 7.3): delete our bond, re-bond once */
                if (ble_gap_conn_find(S.conn, &d) == 0)
                    ble_store_util_delete_peer(&d.peer_id_addr);
                if (S.bond_retry_done)
                    S.problem = LP_PAIR_AGAIN;
                S.bond_retry_done = true;
            }
            teardown(now, "encryption");
            return;
        }
        {
            /* PumpX2 starts the login only once the OS reports BONDED (TandemPump.java:102-130):
             * nothing goes to the pump until this link is both encrypted and bonded. */
            struct ble_gap_conn_desc d;
            if (ble_gap_conn_find(S.conn, &d) != 0) {
                teardown(now, "link gone");
                return;
            }
            ESP_LOGI(TAG, "link security: encrypted %u authenticated %u bonded %u key size %u",
                     d.sec_state.encrypted, d.sec_state.authenticated, d.sec_state.bonded, d.sec_state.key_size);
            ESP_LOGI(TAG, "pump id addr type %u %02x:%02x:%02x:%02x:%02x:%02x (bond key; a new pairing on every "
                     "connect means it differs from the connect address)", d.peer_id_addr.type, d.peer_id_addr.val[5],
                     d.peer_id_addr.val[4], d.peer_id_addr.val[3], d.peer_id_addr.val[2], d.peer_id_addr.val[1],
                     d.peer_id_addr.val[0]);
            if (!d.sec_state.encrypted || !d.sec_state.bonded) {
                teardown(now, "link not encrypted and bonded");
                return;
            }
        }
        if (ble_gattc_exchange_mtu(S.conn, mtu_cb, NULL)) /* request 185 (sdkconfig) */
            teardown(now, "mtu");
        else
            set_state(ST_MTU, now + STEP_TIMEOUT_MS);
        return;
    case EV_DISC_DONE:
        if (S.st != ST_DISCOVER)
            return;
        if (e->status || !S.h_val[CHR_CURRENT_STATUS] || !S.h_val[CHR_AUTHORIZATION] ||
            !S.h_val[CHR_QUALIFYING_EVENTS] || !S.h_cccd[CHR_CURRENT_STATUS] || !S.h_cccd[CHR_AUTHORIZATION] ||
            !S.h_cccd[CHR_QUALIFYING_EVENTS]) {
            teardown(now, "required characteristics missing");
            return;
        }
        S.subscribe_next = 0;
        set_state(ST_SUBSCRIBE, now + STEP_TIMEOUT_MS);
        subscribe_next(now);
        return;
    case EV_WRITE_DONE:
        S.tx_busy = false;
        if (S.conn == BLE_HS_CONN_HANDLE_NONE)
            return;
        if (e->status) { /* ATT errors are 0x100 + the ATT error code */
            ESP_LOGW(TAG, "write h %u done: status 0x%x", e->handle, e->status);
            teardown(now, "write failed");
            return;
        }
        if (S.st == ST_SUBSCRIBE && !S.tx_n)
            subscribe_next(now);
        tx_kick();
        return;
    case EV_NOTIFY: {
        bool known = false;
        for (int c = 0; c < CHR_COUNT; c++)
            known |= used_chr(c) && S.h_val[c] == e->handle;
        if (S.st != ST_READY || !known) /* header bytes only: remaining, txId, opcode, txId, length */
            ESP_LOGD(TAG, "%s h %u len %u in %s: %02x %02x %02x %02x %02x", e->status ? "indication" : "notify",
                     e->handle, e->len, ST_NAME[S.st], e->data[0], e->data[1], e->data[2], e->data[3], e->data[4]);
        if (!S.sess_active || (S.st != ST_AUTH && S.st != ST_READY))
            return;
        for (int c = 0; c < CHR_COUNT; c++)
            if (used_chr(c) && S.h_val[c] == e->handle) {
                enum sess_result r = session_notify(&S.sess, (enum chr)c, e->data, e->len, now);
                log_readings(now);
                on_session_result(r, now);
                if (S.st == ST_AUTH && S.sess.authed)
                    on_ready(now);
            }
        return;
    }
    case EV_DISCONNECTED:
        ESP_LOGW(TAG, "disconnected, reason 0x%x", e->status);
        if (e->conn != S.conn)
            return; /* an old link we already gave up on */
        link_lost(now);
        return;
    }
}

static void supervise(int64_t now)
{
    if (S.tx_retry && S.conn != BLE_HS_CONN_HANDLE_NONE) {
        S.tx_retry = false;
        tx_kick();
    }
    if (S.deadline && now >= S.deadline) {
        switch (S.st) {
        case ST_BACKOFF: start_scan(now); break;
        case ST_TERMINATING: link_lost(now); break; /* never got the disconnect event */
        case ST_WAIT_SYNC: /* the controller never synced: only a restart helps */
            ESP_LOGE(TAG, "no BLE host sync: restart");
            stop_screen("NO DATA", "RESTARTING", NULL);
            esp_restart();
            break;
        default: teardown(now, "step timeout"); break;
        }
    }
    if (S.sess_active && (S.st == ST_AUTH || S.st == ST_READY)) {
        enum sess_result r = session_tick(&S.sess, now);
        on_session_result(r, now);
        if (S.sess_active && S.have_code == false && S.pairing_step && S.pump.have_egv && S.st == ST_READY)
            S.pairing_step = NULL;
        else if (S.st == ST_AUTH && S.have_code) {
            static const char *const STEP[] = {"JPAKE 1/4", "JPAKE 1/4", "JPAKE 2/4", "JPAKE 3/4", "JPAKE 4/4"};
            if (S.sess.jp.step <= JP_4)
                S.pairing_step = STEP[S.sess.jp.step];
        }
    }
    /* Second watchdog (report 7.3): the pump is in range but the link never comes up. */
    bool seen = now - S.last_seen < 60000 && S.last_seen;
    if (S.not_ready_since && seen && S.st != ST_IDLE) {
        int64_t down = now - S.not_ready_since;
        if (down > RESTART_MS) {
            ESP_LOGE(TAG, "not ready for 30 min with the pump in range: restart");
            if (S.conn != BLE_HS_CONN_HANDLE_NONE)
                ble_gap_terminate(S.conn, BLE_ERR_REM_USER_CONN_TERM);
            vTaskDelay(pdMS_TO_TICKS(500));
            stop_screen("NO DATA", "RESTARTING", NULL);
            esp_restart();
        }
        if (down > STACK_RESET_MS && now - S.last_stack_reset > STACK_RESET_MS) {
            S.last_stack_reset = now;
            link_lost(now);
            stack_restart();
        }
    }
}

/* ---- screen, battery, button ---- */
static void end_link(void)
{
    if (S.conn != BLE_HS_CONN_HANDLE_NONE) { /* clean link termination first (ControlX2 9d9510678c) */
        ble_gap_terminate(S.conn, BLE_ERR_REM_USER_CONN_TERM);
        vTaskDelay(pdMS_TO_TICKS(500));
    }
}

static void controlled_stop_lowbatt(int mv)
{
    char v[16];
    snprintf(v, sizeof v, "%d.%02d V", mv / 1000, mv % 1000 / 10);
    end_link();
    stop_screen("OFF - BATTERY", "CHARGE ME", v);
    store_save_ride();
    rtc_set_lowbatt(true);
    power_deep_sleep(LOWBATT_RECHECK_S);
}

/* Hold-up (G9): the battery is gone and the supercap is running the board. Draw NO DATA first,
 * the only thing that matters with seconds of energy left; no link teardown, no flash write
 * (the summary is saved at the next boot). */
static void power_lost_stop(void)
{
    ESP_LOGE(TAG, "battery side lost: power-loss stop on the hold-up supercap");
    ride_stats_t *st = rtc_stats();
    if (st->power_lost < 255)
        st->power_lost++;
    rtc_ride_commit();
    stop_screen("NO DATA", "POWER LOST", "CHECK BATTERY");
    power_power_lost();
}

/* The button wakes the loop at once, so an idle loop need not poll it. A level interrupt (the only
 * kind that also wakes light sleep) repeats while the button is down: off until the release. */
static volatile bool btn_irq;
static void on_button(void *arg)
{
    (void)arg;
    static const ev_t e = {.type = EV_BUTTON};
    BaseType_t woken = pdFALSE;
    gpio_intr_disable(PIN_BUTTON);
    btn_irq = true;
    xQueueSendFromISR(evq, &e, &woken);
    portYIELD_FROM_ISR(woken);
}

/* Nothing here needs the 100 ms tick: the link is up or being scanned for, no request, write,
 * button press or step deadline is pending. Pump events and the button still wake the loop. */
static bool loop_idle(void)
{
    return (S.st == ST_READY || S.st == ST_SCAN || S.st == ST_IDLE) && !S.tx_busy && !S.tx_retry &&
           !(S.sess_active && (S.sess.busy || S.sess.pending));
}

void ride_run(const pairing_t *pairing, const char *code)
{
    esp_log_level_set(TAG, ESP_LOG_DEBUG); /* the ESP_LOGD lines exist only with CONFIG_LOG_MAXIMUM_LEVEL_DEBUG */
    memset(&S, 0, sizeof S);
    S.conn = BLE_HS_CONN_HANDLE_NONE;
    S.pump.cgm_session = -1;
    S.link_down_since = now_ms();
    if (pairing) {
        S.pair = *pairing;
        S.have_secret = true;
        S.target.type = pairing->addr_type;
        memcpy(S.target.val, pairing->addr, 6);
    }
    if (code) {
        memcpy(S.code, code, 7);
        S.have_code = true;
        S.fresh_bond_done = false;
        S.have_secret = false; /* a new code means a new pairing */
        S.pairing_step = "SCANNING";
    }
    S.problem = S.have_secret || S.have_code ? LP_NONE : LP_NOT_PAIRED;
    bool mmol = store_mmol(), holdup = store_holdup();
    int low_mgdl = store_low_mgdl();

    evq = xQueueCreate(24, sizeof(ev_t));
    gpio_config_t btn = {.pin_bit_mask = 1ull << PIN_BUTTON, .mode = GPIO_MODE_INPUT, .pull_up_en = 1,
                         .intr_type = GPIO_INTR_LOW_LEVEL};
    gpio_install_isr_service(0);
    gpio_isr_handler_add(PIN_BUTTON, on_button, NULL);
    gpio_config(&btn);
    power_riding();
    power_usb_window(now_ms(), true);
    stack_start();
    set_state(ST_WAIT_SYNC, now_ms() + SYNC_TIMEOUT_MS);
    esp_task_wdt_add(NULL);

    static fb_t fb;
    static view_t last_view;
    ride_t *ride = rtc_ride(); /* RTC mirror: a reset mid-ride keeps the graph (G7) */
    ride_stats_t *st = rtc_stats();
    int64_t last_draw = 0, last_batt = -60000, last_tick = now_ms(), last_rssi = 0;
    uint32_t last_reading = 0;
    unsigned live = 0;
    bool low_batt = false, pruned = false, age_drawn = true, dumping = false;
    int batt_pct = -1; /* top bar: reader battery %, -1 until the first reading */
    button_t btn_state = {0};
    offreq_t offreq = {0};
    batt_t batt = {0};
    holdup_t hold = {0};
    ev_t e;

    for (;;) {
        /* The hold-up needs its 100 ms samples (policy.h) to notice a lost battery in time. */
        bool slow = loop_idle() && !holdup && !dumping && !btn_irq && !btn_state.down && !off_armed(&offreq, now_ms());
        bool got = xQueueReceive(evq, &e, pdMS_TO_TICKS(slow ? 1000 : 100)) == pdTRUE;
        esp_task_wdt_reset();
        int64_t now = now_ms();
        if (got)
            handle(&e, now);
        supervise(now);
        dumping = battflash_poll();

        if (holdup && holdup_update(&hold, power_battery_present()))
            power_lost_stop();

        stats_tick(st, S.link_up, (uint32_t)(now - last_tick));
        last_tick = now;
        if (S.link_up && now - last_rssi >= 60000) { /* G5: link quality once a minute */
            int8_t rssi;
            last_rssi = now;
            if (ble_gap_conn_rssi(S.conn, &rssi) == 0) {
                stats_rssi(st, rssi);
                ESP_LOGI(TAG, "rssi %d dBm", rssi);
            }
        }

        /* G3: one battery reading a minute, never during a refresh (sag); at most 10 s late. */
        if (now - last_batt >= 60000 && (!display_busy() || now - last_batt >= 70000)) {
            last_batt = now;
            int mv = power_vbat_mv(), air = display_temp_c();
            ESP_LOGI(TAG, "battery %d mV, air ~%d C (die %d C), state %s", mv, air, display_die_c(), ST_NAME[S.st]);
            stats_power(st, mv, air);
            int64_t pn = pump_now(&S.pump, now); /* G18: a battery/air sample every 10 min for the upload */
            power_log_maybe(rtc_power(), st->ride_ms, pn > 0 ? (uint32_t)pn : 0, mv, air);
            enum batt_state bs = batt_update(&batt, mv, air);
#ifdef BOARD_REVB
            batt_pct = fg_soc_pct();
#else
            batt_pct = batt.avg_mv > 0 ? batt_percent(batt.avg_mv) : -1; /* the smoothed voltage: no load jumps */
#endif
            if (bs == BATT_STOP) {
                battflash_event(BL_LOWBATT, mv, batt_pct, S.link_up, pn > 0 ? (uint32_t)pn : 0);
                controlled_stop_lowbatt(mv);
            }
            low_batt = bs == BATT_WARN;
            battflash_sample(mv, batt_pct, S.link_up, pn > 0 ? (uint32_t)pn : 0);
            rtc_set_uptime((uint32_t)(now / 1000));
#ifdef BOARD_REVB
            revb_charge_poll(); /* charge window 5..45 C, charger state to the log */
#endif
        }

        bool down = gpio_get_level(PIN_BUTTON) == 0;
        enum button_ev b = button_update(&btn_state, down, now, OFF_HOLD_MS);
        if (btn_irq && !down) {
            btn_irq = false;
            gpio_intr_enable(PIN_BUTTON);
        }
        power_usb_window(now, b == BTN_PRESS);
        bool force = false;
        if (b == BTN_PRESS) { /* short press: full refresh to clear ghosting */
            display_force_full();
            force = true;
        }
        bool off = off_confirm(&offreq, b, now); /* W17: a second hold after a release */
        if (off || auto_off_due(S.link_up, S.link_down_since, now)) {
            ESP_LOGW(TAG, "off: %s", off ? "button held twice" : "no pump link for 3 h");
            int64_t pn = pump_now(&S.pump, now);
            battflash_event(BL_OFF, power_vbat_mv(), batt_pct, S.link_up, pn > 0 ? (uint32_t)pn : 0);
            end_link();
            store_save_ride();
            power_off(off ? NULL : "NO PUMP 3 HOURS");
        }

        if (!pruned && S.pump.have_clock) { /* the RTC graph against this pump's clock */
            ride_prune_future(ride, (uint32_t)pump_now(&S.pump, now));
            pruned = true;
        }
        bool new_reading = false;
        if (S.pump.have_egv && S.pump.egv.reading_time && S.pump.egv.reading_time != last_reading) {
            last_reading = S.pump.egv.reading_time;
            new_reading = true;
            uint8_t es = S.pump.egv.status;
            if (es == EGV_VALID || es == EGV_LOW || es == EGV_HIGH) { /* W16: LO/HI at the floor/ceiling */
                ride_add(ride, last_reading, es == EGV_LOW ? RIDE_LO_MGDL : es == EGV_HIGH ? RIDE_HI_MGDL
                                                                                       : S.pump.egv.mgdl);
                stats_reading(st);
            }
        }
        ui_in_t in = {.pump = &S.pump, .link_up = S.link_up, .link_down_since_ms = S.link_down_since,
                      .problem = S.problem, .pairing_step = S.pairing_step, .low_batt = low_batt,
                      .have_batt = batt_pct >= 0, .batt_pct = batt_pct,
                      .cold = display_temp_c() < COLD_WARN_C, .mmol = mmol, .low_mgdl = low_mgdl,
                      .off_armed = off_armed(&offreq, now)};
        view_t v;
        view_compute(&in, now, &v);
        stats_low(st, v.alert == GA_LOW);
        rtc_ride_commit();
        view_t seen = v; /* an age the top bar has no room for is no reason to refresh the panel */
        if (!age_drawn)
            memcpy(seen.age, last_view.age, sizeof seen.age);
        if (force || new_reading || memcmp(&seen, &last_view, sizeof seen) || now - last_draw >= 60000) {
            last_view = v;
            last_draw = now;
            age_drawn = render_main(&fb, &v, ride, pump_now(&S.pump, now), live++);
            display_frame(&fb, v.current, new_reading);
        }
    }
}
