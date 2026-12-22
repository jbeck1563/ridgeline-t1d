#include "revb.h"

#include <stdio.h>

#include "board.h"
#include "driver/gpio.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_log.h"
#include "esp_rom_sys.h"
#include "fuelgauge.h"
#include "policy.h"

static const char *TAG = "revb";
const char *const CHG_NAME[] = {"done/off", "charging", "fault (TS, OVP or heat)", "latched fault (timer/OCP)"};

static adc_oneshot_unit_handle_t adc;
static adc_channel_t ch_ts, ch_vbus;
static adc_cali_handle_t cal_ts, cal_vbus;
static bool charge_ok = true; /* matches /CE's pull-down: charging enabled at boot */
static int last_temp = -100;

static adc_cali_handle_t cali(adc_channel_t ch)
{
    adc_cali_handle_t h = NULL;
    adc_cali_curve_fitting_config_t cf = {.unit_id = ADC_UNIT_1, .chan = ch, .atten = ADC_ATTEN_DB_12,
                                          .bitwidth = ADC_BITWIDTH_DEFAULT};
    return adc_cali_create_scheme_curve_fitting(&cf, &h) == ESP_OK ? h : NULL;
}

void revb_init(void)
{
    gpio_config_t out = {.pin_bit_mask = 1ull << PIN_CHG_CE | 1ull << PIN_WDT_DONE | 1ull << PIN_WDT_ARM,
                         .mode = GPIO_MODE_OUTPUT};
    gpio_config(&out);
    gpio_set_level(PIN_CHG_CE, 0);
    gpio_set_level(PIN_WDT_DONE, 0);
    gpio_set_level(PIN_WDT_ARM, 0);
    gpio_config_t in = {.pin_bit_mask = 1ull << PIN_CHG_STAT1 | 1ull << PIN_CHG_STAT2 | 1ull << PIN_FG_ALRT,
                        .mode = GPIO_MODE_INPUT}; /* external pull-ups */
    gpio_config(&in);
    fg_init();
    adc_unit_t unit;
    adc_oneshot_unit_init_cfg_t uc = {.unit_id = ADC_UNIT_1};
    if (adc_oneshot_new_unit(&uc, &adc) != ESP_OK || adc_oneshot_io_to_channel(PIN_TS_ADC, &unit, &ch_ts) != ESP_OK ||
        adc_oneshot_io_to_channel(PIN_VBUS_SENSE, &unit, &ch_vbus) != ESP_OK) {
        ESP_LOGE(TAG, "ADC unavailable: no USB sense, charge window off");
        adc = NULL;
        return;
    }
    adc_oneshot_chan_cfg_t cc = {.atten = ADC_ATTEN_DB_12, .bitwidth = ADC_BITWIDTH_DEFAULT};
    adc_oneshot_config_channel(adc, ch_ts, &cc);
    adc_oneshot_config_channel(adc, ch_vbus, &cc);
    cal_ts = cali(ch_ts);
    cal_vbus = cali(ch_vbus);
}

static int pin_mv(adc_channel_t ch, adc_cali_handle_t cal)
{
    if (!adc)
        return -1;
    int sum = 0, n = 0;
    for (int i = 0; i < 8; i++) {
        int raw, mv;
        if (adc_oneshot_read(adc, ch, &raw) != ESP_OK)
            continue;
        sum += cal && adc_cali_raw_to_voltage(cal, raw, &mv) == ESP_OK ? mv : raw * 3100 / 4095;
        n++;
    }
    return n ? sum / n : -1;
}

bool revb_usb_present(void)
{
    int mv = pin_mv(ch_vbus, cal_vbus);
    return mv > 0 && mv * VBUS_DIV_NUM / VBUS_DIV_DEN >= VBUS_PRESENT_MV;
}

enum chg_state revb_charger(void)
{
    int s1 = gpio_get_level(PIN_CHG_STAT1), s2 = gpio_get_level(PIN_CHG_STAT2);
    return s1 ? (s2 ? CHG_DONE_OR_OFF : CHG_CHARGING) : (s2 ? CHG_FAULT : CHG_LATCHED);
}

void revb_charge_poll(void)
{
    int t;
    /* The TS current source runs only with an adapter on IN: no USB, nothing to decide. */
    if (!revb_usb_present() || !ntc_temp_c(pin_mv(ch_ts, cal_ts), &t))
        return;
    last_temp = t;
    bool ok = charge_allowed(charge_ok, t);
    if (ok != charge_ok)
        ESP_LOGW(TAG, "battery %d C: charging %s", t, ok ? "resumed" : "paused (outside 5..45 C)");
    charge_ok = ok;
    gpio_set_level(PIN_CHG_CE, ok ? 0 : 1);
    char line[96];
    revb_charge_text(line, sizeof line);
    ESP_LOGI(TAG, "%s", line);
}

void revb_charge_text(char *buf, int len)
{
    bool usb = revb_usb_present();
    snprintf(buf, len, "USB %s, charger %s%s, battery NTC %d C, gauge %d %%", usb ? "in" : "out",
             CHG_NAME[revb_charger()], charge_ok ? "" : " (paused by firmware: temperature)",
             usb ? last_temp : -100, fg_soc_pct());
}

void revb_wdt_feed(void)
{
    gpio_set_level(PIN_WDT_DONE, 1);
    esp_rom_delay_us(10); /* TPL5010 tDONE min 100 ns */
    gpio_set_level(PIN_WDT_DONE, 0);
}

void revb_wdt_arm(bool on)
{
    if (on)
        revb_wdt_feed();
    gpio_set_level(PIN_WDT_ARM, on);
    ESP_LOGI(TAG, "hardware watchdog %s", on ? "armed" : "disarmed");
}
