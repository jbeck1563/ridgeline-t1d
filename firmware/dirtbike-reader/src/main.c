/* Dirt bike reader: read-only glucose display for a t:slim X2 on a Heltec Vision Master E290.
 * Spec: docs/dirtbike-reader-protocol.md. Boot order (report 7.1, 7.4, 7.6):
 * battery check, NO DATA on screen, then setup mode or riding mode, never both radios. */
#include "ble.h"
#include "board.h"
#include "display.h"
#include "driver/gpio.h"
#include "driver/rtc_io.h"
#include "esp_log.h"
#include "esp_sleep.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "power.h"
#include "setup.h"
#include "store.h"

static const char *TAG = "main";

static bool button_held(void)
{
    gpio_config_t btn = {.pin_bit_mask = 1ull << PIN_BUTTON, .mode = GPIO_MODE_INPUT, .pull_up_en = 1};
    gpio_config(&btn);
    for (int t = 0; t < BUTTON_HOLD_MS; t += 50) {
        if (gpio_get_level(PIN_BUTTON))
            return false;
        vTaskDelay(pdMS_TO_TICKS(50));
    }
    return true;
}

void app_main(void)
{
    store_init();
    power_init();
    int mv = power_vbat_mv();
    esp_reset_reason_t rr = esp_reset_reason();
    esp_sleep_wakeup_cause_t wake = esp_sleep_get_wakeup_cause();
    if (wake != ESP_SLEEP_WAKEUP_UNDEFINED) /* the ext0 pad stays an RTC IO after deep sleep */
        rtc_gpio_deinit(PIN_BUTTON);

    /* Asleep for low battery: the screen still says OFF - BATTERY; go back to sleep until the
     * cell recovers above the hysteresis threshold (no boot loop on a cold cell). */
    if (rtc_lowbatt()) {
        if (mv > 0 && mv < VBAT_RESUME_MV)
            power_deep_sleep(LOWBATT_RECHECK_S);
        rtc_set_lowbatt(false);
    }
    store_log_reset((uint8_t)rr);
    ESP_LOGI(TAG, "boot: reset reason %d, battery %d mV", rr, mv);

    /* Erase whatever the panel kept from before this reset, before any radio starts. */
    display_start();
    display_message("NO DATA", "CONNECTING", NULL);

    if (mv > 0 && mv < VBAT_LOW_MV) {
        display_message("OFF - BATTERY", "CHARGE ME", NULL);
        rtc_set_lowbatt(true);
        power_deep_sleep(LOWBATT_RECHECK_S);
    }

#ifdef SIM
    ride_run(NULL, NULL); /* sim_pump.c: no radios, the fake pump in place of the link */
#endif
    pairing_t p;
    bool paired = store_load_pairing(&p);
    char code[7];
    bool have_code = rtc_take_code(code);
    /* The press that woke the reader from OFF is not a setup hold: setup needs a power-on. */
    if ((wake != ESP_SLEEP_WAKEUP_EXT0 && button_held()) || (!paired && !have_code))
        setup_run();
    ride_run(paired ? &p : NULL, have_code ? code : NULL);
}
