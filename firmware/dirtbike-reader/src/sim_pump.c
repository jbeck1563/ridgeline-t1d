/* e290-sim only (platformio.ini): riding mode for the Velxio simulator, which has no Bluetooth.
 * The real session (login rounds 3/4, status schedule) talks in process to the host tests' fake
 * pump, and the real view and render code draw the screen. A clock SPEED times faster than real
 * time runs a fixed demo cycle, so every state shows within two minutes:
 *   0-40 s   readings every 5 pump minutes, the ride graph and trend arrow follow a glucose curve
 *   40-85 s  pump out of range: NO PUMP LINK, the value goes OLD after 6 min, then dashes after 15
 *   85-120 s readings again with the battery at 3.50 V: LOW BATT
 * The curve (3 pump hours, 6 real minutes) dips to 3.3 mmol/L, so every few cycles the trough
 * draws the LOW GLUCOSE screen. */
#include <math.h>
#include <string.h>

#include "ble.h"
#include "board.h"
#include "display.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_task_wdt.h"
#include "esp_timer.h"
#include "fake_pump.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "policy.h"
#include "power.h"
#include "render.h"
#include "session.h"
#include "view.h"

static const char *TAG = "sim";
#define SPEED 30
#define CYCLE_S 120
#define PUMP_T0 600000000u /* pump clock at boot, s since 2008 */
#define CODE "123456"
static const uint8_t SECRET[32] = {0x51, 0x4d}; /* the pairing both sides "remember" */

extern int sim_vbat_mv; /* power.c */

static fake_pump_t pump;
static session_t sess;
static pump_data_t pd;
static bool active, link_up;
static int64_t link_down_since;

int host_rng(void *ctx, unsigned char *out, size_t len) /* fake_pump.c */
{
    (void)ctx;
    esp_fill_random(out, len);
    return 0;
}
static int io_rng(void *u, unsigned char *out, size_t n) { return host_rng(u, out, n); }

static int io_write(void *u, const packets_t *p)
{
    (void)u;
    for (int i = 0; i < p->count; i++)
        pump_write(&pump, p->chr, p->data[i], p->len[i]);
    return 0;
}
static int io_qe_clear(void *u)
{
    (void)u;
    pump_write(&pump, CHR_QUALIFYING_EVENTS, QE_CLEAR, sizeof QE_CLEAR);
    return 0;
}
static void io_log(void *u, const char *msg)
{
    (void)u;
    ESP_LOGW(TAG, "session: %s", msg);
}

static uint16_t curve(uint32_t t) { return (uint16_t)(150 + 90 * sinf((float)t * 6.2832f / 10800)); }

static uint8_t arrow(uint32_t t)
{ /* HomeScreenMirror icon from the curve's slope in mg/dL per minute */
    float r = (float)(curve(t + 300) - curve(t)) / 5;
    return r >= 3 ? 1 : r >= 2 ? 2 : r >= 1 ? 3 : r > -1 ? 4 : r > -2 ? 5 : r > -3 ? 6 : 7;
}

static void link_end(int64_t now, const char *why)
{
    ESP_LOGW(TAG, "link down: %s", why);
    session_end(&sess);
    pump_free(&pump);
    active = false;
    if (link_up)
        link_down_since = now;
    link_up = false;
}

/* Deliver the pump's notifications at once: a reply never waits for the next tick. */
static void deliver(int64_t now)
{
    static notif_t q[64];
    while (active && pump.nout) {
        int n = pump.nout;
        memcpy(q, pump.out, n * sizeof q[0]);
        pump.nout = 0;
        for (int i = 0; i < n && active; i++) {
            enum sess_result r = session_notify(&sess, q[i].chr, q[i].d, q[i].n, now);
            if (r != SESS_RUN && r != SESS_PAIRED)
                link_end(now, "session ended");
        }
    }
}

void ride_run(const pairing_t *pairing, const char *code)
{
    (void)pairing, (void)code;
    static fb_t fb;
    static ride_t ride;
    static view_t last_view;
    pd.cgm_session = -1;
    for (int k = 24; k > 0; k--) /* two hours of canned history for the ride graph */
        ride_add(&ride, PUMP_T0 - PUMP_T0 % 300 - k * 300, curve(PUMP_T0 - k * 300));
    bool mmol = store_mmol();
    int low_mgdl = store_low_mgdl();
    esp_task_wdt_add(NULL);
    gpio_config_t btn = {.pin_bit_mask = 1ull << PIN_BUTTON, .mode = GPIO_MODE_INPUT, .pull_up_en = 1};
    gpio_config(&btn);
    int64_t last_draw = 0;
    uint32_t last_reading = 0;
    unsigned live = 0;
    button_t btn_state = {0};
    offreq_t offreq = {0};
    int phase_was = -1;
    ESP_LOGI(TAG, "fake pump, clock x%d, %d s demo cycle", SPEED, CYCLE_S);

    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(100));
        esp_task_wdt_reset();
        int64_t real = esp_timer_get_time() / 1000, now = real * SPEED;
        int s = (int)(real / 1000 % CYCLE_S), phase = s < 40 ? 0 : s < 85 ? 1 : 2;
        if (phase != phase_was) {
            static const char *const NAME[] = {"readings", "pump out of range", "readings, low battery"};
            ESP_LOGI(TAG, "demo: %s", NAME[phase]);
            phase_was = phase;
        }
        sim_vbat_mv = phase == 2 ? 3500 : 3900;

        if (phase == 1 && active)
            link_end(now, "pump out of range");
        if (phase != 1 && !active) {
            pump_init(&pump, CODE, SECRET);
            session_io_t io = {io_write, io_qe_clear, io_log, NULL, io_rng, NULL};
            active = session_start(&sess, &io, &pd, NULL, SECRET, now) == 0;
            if (!active)
                pump_free(&pump);
        }
        if (active) {
            uint32_t pt = PUMP_T0 + (uint32_t)(now / 1000), rt = pt - pt % 300;
            pump.clock = pt;
            if (rt != pump.reading_time) { /* a new CGM reading every 5 pump minutes */
                pump.reading_time = rt;
                pump.mgdl = curve(rt);
                pump.arrow = arrow(rt);
                if (sess.authed)
                    pump_event(&pump, QE_CGM_CHANGE);
            }
            deliver(now);
            if (active) {
                enum sess_result r = session_tick(&sess, now);
                if (r != SESS_RUN && r != SESS_PAIRED)
                    link_end(now, "session ended");
                deliver(now);
            }
            if (active && sess.authed && !link_up) {
                link_up = true;
                ESP_LOGI(TAG, "link up");
            }
        }

        /* real time, not the demo clock: the 3 s hold is the bike's */
        enum button_ev b = button_update(&btn_state, gpio_get_level(PIN_BUTTON) == 0, real, OFF_HOLD_MS);
        bool force = false;
        if (b == BTN_PRESS) { /* short press: full refresh, as on the bike */
            display_force_full();
            force = true;
        }
        if (off_confirm(&offreq, b, real)) {
            ESP_LOGW(TAG, "off: button held twice");
            power_off(NULL);
        }

        int mv = power_vbat_mv();
        bool new_reading = false;
        if (pd.have_egv && pd.egv.reading_time != last_reading) {
            last_reading = pd.egv.reading_time;
            new_reading = true;
            if (pd.egv.status == EGV_VALID)
                ride_add(&ride, last_reading, pd.egv.mgdl);
            ESP_LOGI(TAG, "reading %u mg/dL", pd.egv.mgdl);
        }
        ui_in_t in = {.pump = &pd, .link_up = link_up, .link_down_since_ms = link_down_since,
                      .problem = LP_NONE, .low_batt = mv > 0 && mv < VBAT_RESUME_MV,
                      .cold = display_temp_c() < COLD_WARN_C, .mmol = mmol, .low_mgdl = low_mgdl,
                      .off_armed = off_armed(&offreq, real)};
        view_t v;
        view_compute(&in, now, &v);
        if (force || new_reading || memcmp(&v, &last_view, sizeof v) || now - last_draw >= 60000) {
            last_view = v;
            last_draw = now;
            render_main(&fb, &v, &ride, pump_now(&pd, now), live++);
            display_frame(&fb, v.current, new_reading);
        }
    }
}
