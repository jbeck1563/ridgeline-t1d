#include "power.h"

#include "board.h"
#include "driver/gpio.h"
#include "display.h"
#include "driver/rtc_io.h"
#include "driver/usb_serial_jtag.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_log.h"
#include "esp_pm.h"
#include "esp_sleep.h"
#include "esp_task_wdt.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "store.h"
#ifdef BOARD_REVB
#include "fuelgauge.h"
#include "revb.h"
#endif

static const char *TAG = "power";
#ifndef BOARD_REVB /* Rev B reads the battery with the fuel gauge */
static adc_oneshot_unit_handle_t adc;
static adc_cali_handle_t cali;
static adc_channel_t chan;
#endif
static esp_pm_lock_handle_t boost_cpu, boost_sleep, usb_awake;
static int scale_milli = VBAT_SCALE_MILLI;

void power_init(void)
{
    scale_milli = store_vbat_scale_milli();
#ifdef BOARD_REVB /* the battery is read by the MAX17048; the hold-up sense has its own pull-up */
    revb_init();
    gpio_config_t sense = {.pin_bit_mask = 1ull << PIN_HOLDUP_SENSE, .mode = GPIO_MODE_INPUT};
    gpio_config(&sense);
#else
    gpio_config_t out = {.pin_bit_mask = 1ull << PIN_ADC_CTRL, .mode = GPIO_MODE_OUTPUT};
    gpio_config(&out);
    gpio_set_level(PIN_ADC_CTRL, 0);
    gpio_config_t sense = {.pin_bit_mask = 1ull << PIN_HOLDUP_SENSE, .mode = GPIO_MODE_INPUT, .pull_up_en = 1};
    gpio_config(&sense); /* harmless when nothing is fitted: the pin is free on the header */
    adc_unit_t unit;
    adc_oneshot_unit_init_cfg_t uc = {.unit_id = ADC_UNIT_1};
    if (adc_oneshot_io_to_channel(PIN_VBAT_ADC, &unit, &chan) != ESP_OK || adc_oneshot_new_unit(&uc, &adc) != ESP_OK) {
        ESP_LOGE(TAG, "battery ADC unavailable");
        adc = NULL;
        return;
    }
    adc_oneshot_chan_cfg_t cc = {.atten = ADC_ATTEN_DB_12, .bitwidth = ADC_BITWIDTH_DEFAULT};
    adc_oneshot_config_channel(adc, chan, &cc);
    adc_cali_curve_fitting_config_t cf = {.unit_id = ADC_UNIT_1, .chan = chan, .atten = ADC_ATTEN_DB_12,
                                          .bitwidth = ADC_BITWIDTH_DEFAULT};
    if (adc_cali_create_scheme_curve_fitting(&cf, &cali) != ESP_OK)
        cali = NULL;
#endif
}

#if defined(BOARD_REVB)
int power_vbat_pin_mv(void) { return fg_vcell_mv(); }
#elif defined(SIM)
int sim_vbat_mv = 3900; /* the simulator's ADC reads 0; sim_pump.c sets the demo value */
int power_vbat_pin_mv(void) { return sim_vbat_mv * 1000 / scale_milli; }
#else
int power_vbat_pin_mv(void)
{
    if (!adc)
        return -1;
    gpio_set_level(PIN_ADC_CTRL, 1); /* enable the divider, wait, sample x16, disable */
    vTaskDelay(pdMS_TO_TICKS(2));
    int sum = 0, n = 0;
    for (int i = 0; i < 16; i++) {
        int raw, mv;
        if (adc_oneshot_read(adc, chan, &raw) != ESP_OK)
            continue;
        if (cali && adc_cali_raw_to_voltage(cali, raw, &mv) == ESP_OK)
            sum += mv;
        else
            sum += raw * 3100 / 4095;
        n++;
    }
    gpio_set_level(PIN_ADC_CTRL, 0);
    return n ? sum / n : -1;
}
#endif

int power_vbat_mv(void)
{
    int pin = power_vbat_pin_mv();
    return pin > 0 ? pin * scale_milli / 1000 : -1;
}

int power_vbat_scale_milli(void) { return scale_milli; }
void power_set_vbat_scale_milli(int s) { scale_milli = s; }

bool power_battery_present(void) { return gpio_get_level(PIN_HOLDUP_SENSE) == 0; }

/* Idle at 40 MHz (80 while the BLE driver holds the bus clock); any running task or interrupt gets
 * 240 MHz, and power_boost() holds 240 through the login's idle gaps too. */
static void pm_configure(bool light_sleep)
{
    esp_pm_config_t pm = {.max_freq_mhz = 240, .min_freq_mhz = 40, .light_sleep_enable = light_sleep};
    esp_err_t e = esp_pm_configure(&pm);
    if (e != ESP_OK)
        ESP_LOGW(TAG, "esp_pm_configure: %s", esp_err_to_name(e));
}

#ifdef LIGHT_SLEEP /* env e290-lightsleep: automatic light sleep, under test (POWER.md, README M6) */
static bool light_sleep_on;

static void light_sleep_start(void)
{
    /* ESP-IDF floats every pin during light sleep. These outputs must keep their level: */
    static const gpio_num_t keep[] = {
        PIN_VEXT, /* panel supply: off */
#ifdef BOARD_REVB
        PIN_WDT_ARM, PIN_WDT_DONE, PIN_CHG_CE, /* watchdog armed, charge window */
#else
        PIN_ADC_CTRL, /* battery divider: off */
#endif
    };
    for (size_t i = 0; i < sizeof keep / sizeof keep[0]; i++)
        gpio_sleep_sel_dis(keep[i]);
#ifndef BOARD_REVB /* the S3R8's unused PSRAM leaks when its chip select (GPIO26) floats */
    gpio_sleep_set_pull_mode(GPIO_NUM_26, GPIO_PULLUP_ONLY);
#endif
    gpio_wakeup_enable(PIN_BUTTON, GPIO_INTR_LOW_LEVEL);
    esp_sleep_enable_gpio_wakeup();
    pm_configure(true);
    light_sleep_on = true;
    ESP_LOGI(TAG, "automatic light sleep on (not while a PC is connected)");
}

/* Before deep sleep: automatic light sleep leaves its last wake timer (milliseconds) and the button
 * armed, and deep sleep would wake on them at once. */
static void light_sleep_stop(void)
{
    if (!light_sleep_on)
        return;
    pm_configure(false);
    gpio_wakeup_disable(PIN_BUTTON);
    esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_GPIO);
    esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_TIMER);
}
#endif

void power_riding(void)
{
    /* No automatic light sleep by default until the M6 soak shows it adds no link drops (report 5.3,
     * moonshot W8): light sleep, BLE timing and SPI e-paper together are a known class of timing bugs. */
#ifdef LIGHT_SLEEP
    light_sleep_start();
#else
    pm_configure(false);
#endif
    esp_pm_lock_create(ESP_PM_CPU_FREQ_MAX, 0, "jpake", &boost_cpu);
    esp_pm_lock_create(ESP_PM_NO_LIGHT_SLEEP, 0, "jpake", &boost_sleep);
    esp_pm_lock_create(ESP_PM_APB_FREQ_MAX, 0, "usb", &usb_awake); /* USB clock on, no light sleep */
#ifdef BOARD_REVB
    revb_wdt_arm(true); /* fed after each completed refresh (display.c) */
#endif
}

void power_usb_window(int64_t now_ms, bool open)
{
    static int64_t until;
    static bool held;
    /* Not CONFIG_USJ_NO_AUTO_LS_ON_CONNECTION: a tick delayed by a flash erase reads as a disconnect
     * there, and one light sleep drops the PC's connection. Here a disconnect must last. */
#ifdef LIGHT_SLEEP
    open |= usb_serial_jtag_is_connected();
#endif
    if (open)
        until = now_ms + USB_WINDOW_MS;
    bool hold = now_ms < until;
    if (!usb_awake || hold == held)
        return;
    held = hold;
    if (hold)
        esp_pm_lock_acquire(usb_awake);
    else
        esp_pm_lock_release(usb_awake);
}

void power_boost(bool on)
{
    static bool held;
    if (!boost_cpu || on == held)
        return;
    held = on;
    if (on) {
        esp_pm_lock_acquire(boost_cpu);
        esp_pm_lock_acquire(boost_sleep);
    } else {
        esp_pm_lock_release(boost_cpu);
        esp_pm_lock_release(boost_sleep);
    }
}

void power_deep_sleep(int seconds)
{
#ifdef LIGHT_SLEEP
    light_sleep_stop();
#endif
    if (seconds > 0)
        esp_sleep_enable_timer_wakeup((uint64_t)seconds * 1000000ull);
#ifdef BOARD_REVB
    revb_wdt_arm(false); /* asleep, nothing refreshes: the watchdog would reset the reader */
#endif
    rtc_gpio_pullup_en(PIN_BUTTON);
    esp_sleep_enable_ext0_wakeup(PIN_BUTTON, 0);
    ESP_LOGW(TAG, "deep sleep (%d s)", seconds);
    esp_deep_sleep_start();
}

void power_power_lost(void)
{
    /* The screen says NO DATA; sleep until the battery side comes back or the button. */
    rtc_gpio_pullup_en(PIN_HOLDUP_SENSE);
    esp_sleep_enable_ext1_wakeup(1ull << PIN_HOLDUP_SENSE, ESP_EXT1_WAKEUP_ANY_LOW);
    power_deep_sleep(0);
}

void power_off(const char *why)
{
    esp_task_wdt_delete(NULL); /* the refresh and a long hold can outlast the 10 s watchdog */
    display_message("OFF", "PRESS BUTTON", why);
    /* ext0 wakes on a low level: sleeping with the button still down would wake at once */
    while (gpio_get_level(PIN_BUTTON) == 0)
        vTaskDelay(pdMS_TO_TICKS(50));
    vTaskDelay(pdMS_TO_TICKS(50)); /* contact bounce */
    power_deep_sleep(0);
}
