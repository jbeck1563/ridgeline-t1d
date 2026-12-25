#include "display.h"

#include <string.h>

#include "board.h"
#ifdef BOARD_REVB
#include "revb.h"
#endif
#include "driver/temperature_sensor.h"
#include "epd.h"
#include "esp_log.h"
#include "esp_pm.h"
#include "esp_task_wdt.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

static const char *TAG = "display";
#define PARTIALS_PER_FULL 5
#define COLD_MIN_GAP_US (5 * 60 * 1000000LL)

static SemaphoreHandle_t lock, done;
static TaskHandle_t task;
static fb_t pending, shown;
static bool have_pending, pend_current, pend_new, pend_full_req, force_full, last_current, shown_valid;
static temperature_sensor_handle_t tsens;
static volatile int die_c = 20 + DIE_TO_AIR_OFFSET_C;
static volatile bool busy;

static int read_temp(void) /* estimated air temperature (board.h) */
{
    float t;
    if (tsens && temperature_sensor_enable(tsens) == ESP_OK) { /* on only for the read, once a refresh */
        if (temperature_sensor_get_celsius(tsens, &t) == ESP_OK)
            die_c = (int)t;
        temperature_sensor_disable(tsens);
    }
    return die_c - DIE_TO_AIR_OFFSET_C;
}

int display_temp_c(void) { return die_c - DIE_TO_AIR_OFFSET_C; }
int display_die_c(void) { return die_c; }
bool display_busy(void) { return busy; }

static void run(void *arg)
{
    (void)arg;
    static fb_t fb;
    int partials = 0;
    int64_t last_full = 0;
    esp_pm_lock_handle_t awake = NULL; /* no light sleep in the middle of a refresh */
    esp_pm_lock_create(ESP_PM_NO_LIGHT_SLEEP, 0, "epd", &awake);
    esp_task_wdt_add(NULL);
    for (;;) {
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(5000));
        esp_task_wdt_reset();
        xSemaphoreTake(lock, portMAX_DELAY);
        bool have = have_pending, cur = pend_current, fresh = pend_new, sync = pend_full_req;
        bool req_full = sync || force_full;
        if (have)
            fb = pending;
        have_pending = pend_new = pend_full_req = force_full = false;
        xSemaphoreGive(lock);
        if (!have)
            continue;

        int t = read_temp();
        int64_t now = esp_timer_get_time();
        bool cold = t < COLD_FULL_ONLY_C;
        bool full = req_full || !shown_valid || partials >= PARTIALS_PER_FULL || cur != last_current || cold;
        /* Cold: full refreshes only, one per new reading plus one per 5 minutes. */
        if (cold && !req_full && !fresh && cur == last_current && now - last_full < COLD_MIN_GAP_US)
            continue;
        if (awake)
            esp_pm_lock_acquire(awake);
        busy = true;
        bool ok = epd_show(&fb, &shown, full);
        if (!ok) { /* report 8.4: log, re-init once with a full refresh, then give up on this frame */
            ESP_LOGE(TAG, "display fault, retrying with a full refresh");
            ok = epd_show(&fb, &shown, true);
            full = true;
        }
        busy = false;
#ifdef BOARD_REVB
        if (ok) /* the hardware watchdog sees only completed refreshes */
            revb_wdt_feed();
#endif
        if (awake)
            esp_pm_lock_release(awake);
        shown = fb;
        shown_valid = ok;
        last_current = cur;
        partials = full ? 0 : partials + 1;
        if (full)
            last_full = now;
        if (sync)
            xSemaphoreGive(done);
    }
}

void display_start(void)
{
    lock = xSemaphoreCreateMutex();
    done = xSemaphoreCreateBinary();
#ifndef SIM /* Velxio's S3 never sets the sensor's ready bit, so a read would spin forever: stay at 20 C */
    temperature_sensor_config_t tc = TEMPERATURE_SENSOR_CONFIG_DEFAULT(-10, 80);
    if (temperature_sensor_install(&tc, &tsens) != ESP_OK)
        tsens = NULL;
#endif
    epd_init();
    xTaskCreate(run, "display", 6144, NULL, 4, &task);
}

static void submit(const fb_t *fb, bool current, bool new_reading, bool full)
{
    xSemaphoreTake(lock, portMAX_DELAY);
    pending = *fb;
    have_pending = true;
    pend_current = current;
    pend_new |= new_reading;
    pend_full_req |= full;
    xSemaphoreGive(lock);
    xTaskNotifyGive(task);
}

void display_frame(const fb_t *fb, bool current, bool new_reading) { submit(fb, current, new_reading, false); }

void display_force_full(void)
{
    xSemaphoreTake(lock, portMAX_DELAY);
    force_full = true;
    xSemaphoreGive(lock);
}

void display_message(const char *title, const char *line2, const char *line3)
{
    static fb_t fb;
    render_message(&fb, title, line2, line3);
    xSemaphoreTake(done, 0); /* drop a stale completion */
    submit(&fb, false, false, true);
    if (xSemaphoreTake(done, pdMS_TO_TICKS(25000)) != pdTRUE)
        ESP_LOGE(TAG, "message refresh did not complete: %s", title);
}
