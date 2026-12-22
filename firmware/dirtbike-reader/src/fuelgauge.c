/* MAX17048 fuel gauge on I2C (0x36). Defaults are kept: the ModelGauge model, RCOMP 0x97, the
 * 4 % ALRT threshold (the pin is not used) and hibernate. VCELL is 78.125 uV per bit, SOC 1/256 %.
 * shortcut: RCOMP is not temperature-compensated; the SOC is only for the log and the setup page
 * (the low-battery policy runs on VCELL). Add the datasheet's RCOMP update if SOC is ever shown
 * to the rider. */
#include "fuelgauge.h"

#include "board.h"
#include "driver/i2c_master.h"
#include "esp_log.h"

static const char *TAG = "fg";
static i2c_master_dev_handle_t dev;

#define REG_VCELL 0x02
#define REG_SOC 0x04
#define REG_VERSION 0x08

static int read16(uint8_t reg)
{
    uint8_t b[2];
    if (!dev || i2c_master_transmit_receive(dev, &reg, 1, b, 2, 50) != ESP_OK)
        return -1;
    return b[0] << 8 | b[1];
}

bool fg_init(void)
{
    i2c_master_bus_config_t bc = {.i2c_port = I2C_NUM_0, .sda_io_num = PIN_I2C_SDA, .scl_io_num = PIN_I2C_SCL,
                                  .clk_source = I2C_CLK_SRC_DEFAULT, .glitch_ignore_cnt = 7};
    i2c_master_bus_handle_t bus;
    i2c_device_config_t dc = {.dev_addr_length = I2C_ADDR_BIT_LEN_7, .device_address = 0x36, .scl_speed_hz = 100000};
    if (i2c_new_master_bus(&bc, &bus) != ESP_OK || i2c_master_bus_add_device(bus, &dc, &dev) != ESP_OK) {
        ESP_LOGE(TAG, "I2C init failed");
        dev = NULL;
        return false;
    }
    int v = read16(REG_VERSION);
    if (v < 0)
        ESP_LOGE(TAG, "MAX17048 not answering");
    else
        ESP_LOGI(TAG, "MAX17048 version 0x%04x", v);
    return v >= 0;
}

int fg_vcell_mv(void)
{
    int r = read16(REG_VCELL);
    return r < 0 ? -1 : r * 5 / 64; /* 78.125 uV = 5/64 mV */
}

int fg_soc_pct(void)
{
    int r = read16(REG_SOC);
    return r < 0 ? -1 : r >> 8;
}
