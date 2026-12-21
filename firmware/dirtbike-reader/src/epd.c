#include "epd.h"

#include <string.h>

#include "board.h"
#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_log.h"
#include "esp_task_wdt.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "epd";
static spi_device_handle_t spi;

/* Panel RAM is 128 x 296 portrait; the framebuffer is 296 x 128 landscape.
 * shortcut: the rotation direction is unverified until the panel is on the bench; flip
 * EPD_FLIP if the image is upside down (README bench checklist). */
#define EPD_FLIP 0
#define ROW_BYTES 16
#define ROWS 296

/* Partial-refresh LUT from heltec-eink-modules (DEPG0290BNS800 lut_partial.inc, 2024-08-10). */
static const uint8_t LUT_PARTIAL[153] = {
    0x40, 0x00, 0x40, 0x40, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, /* B2B */
    0x00, 0x80, 0x80, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, /* B2W */
    0x00, 0x40, 0x40, 0x40, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, /* W2B */
    0x00, 0x00, 0x00, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, /* W2W */
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, /* VCOM */
    0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x06, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x02, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x22, 0x22, 0x22, 0x22, 0x22, 0x22, 0x00, 0x00, 0x00,
};

#ifdef BOARD_REVB
/* Rev B switches the panel's supply (TPS22917). An unpowered SSD1680 is back-powered through its
 * input clamps by any line left high, so the SPI bus exists only while the panel is on; off, every
 * panel line is a GPIO driven low (CS and RST included). */
#define PANEL_LINES (1ull << PIN_EPD_MOSI | 1ull << PIN_EPD_CLK | 1ull << PIN_EPD_CS | 1ull << PIN_EPD_DC | \
                     1ull << PIN_EPD_RST)

static void lines_low(void)
{
    gpio_config_t out = {.pin_bit_mask = PANEL_LINES, .mode = GPIO_MODE_OUTPUT};
    gpio_config(&out);
    for (int p = 0; p < 64; p++)
        if (PANEL_LINES & (1ull << p))
            gpio_set_level(p, 0);
}

static void bus_up(void)
{
    spi_bus_config_t bus = {.mosi_io_num = PIN_EPD_MOSI, .miso_io_num = -1, .sclk_io_num = PIN_EPD_CLK,
                            .quadwp_io_num = -1, .quadhd_io_num = -1, .max_transfer_sz = ROW_BYTES * ROWS};
    ESP_ERROR_CHECK(spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO));
    spi_device_interface_config_t dev = {.clock_speed_hz = 10 * 1000 * 1000, .mode = 0,
                                         .spics_io_num = PIN_EPD_CS, .queue_size = 1};
    ESP_ERROR_CHECK(spi_bus_add_device(SPI2_HOST, &dev, &spi));
    gpio_set_level(PIN_EPD_RST, 1);
}

static void bus_down(void)
{
    spi_bus_remove_device(spi);
    spi = NULL;
    spi_bus_free(SPI2_HOST);
    lines_low();
}

void epd_init(void)
{
    gpio_config_t out = {.pin_bit_mask = 1ull << PIN_VEXT, .mode = GPIO_MODE_OUTPUT};
    gpio_config(&out);
    gpio_set_level(PIN_VEXT, 0);
    gpio_config_t in = {.pin_bit_mask = 1ull << PIN_EPD_BUSY, .mode = GPIO_MODE_INPUT};
    gpio_config(&in);
    lines_low();
}
#else
void epd_init(void)
{
    gpio_config_t out = {.pin_bit_mask = 1ull << PIN_EPD_DC | 1ull << PIN_EPD_RST | 1ull << PIN_VEXT,
                         .mode = GPIO_MODE_OUTPUT};
    gpio_config(&out);
    gpio_config_t in = {.pin_bit_mask = 1ull << PIN_EPD_BUSY, .mode = GPIO_MODE_INPUT};
    gpio_config(&in);
    gpio_set_level(PIN_VEXT, 0);
    spi_bus_config_t bus = {.mosi_io_num = PIN_EPD_MOSI, .miso_io_num = -1, .sclk_io_num = PIN_EPD_CLK,
                            .quadwp_io_num = -1, .quadhd_io_num = -1, .max_transfer_sz = ROW_BYTES * ROWS};
    ESP_ERROR_CHECK(spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO));
    spi_device_interface_config_t dev = {.clock_speed_hz = 10 * 1000 * 1000, .mode = 0,
                                         .spics_io_num = PIN_EPD_CS, .queue_size = 1};
    ESP_ERROR_CHECK(spi_bus_add_device(SPI2_HOST, &dev, &spi));
}
#endif

#ifdef SIM
#include "soc/spi_struct.h"

/* Velxio's S3 SPI model sends only the 64-byte CPU buffer on SPI_USR and never sets
 * SPI_TRANS_DONE, so spi_device_polling_transmit() never returns, with DMA or without.
 * Drive the buffer by hand, as the Arduino SPI library does; the bus set-up above stays. */
static void tx(int dc, const uint8_t *d, size_t n)
{
    static bool cs_gpio;
    if (!cs_gpio) { /* the panel model sees CS only as a GPIO, as the Arduino sketches drive it */
        gpio_config_t cs = {.pin_bit_mask = 1ull << PIN_EPD_CS, .mode = GPIO_MODE_OUTPUT};
        gpio_config(&cs);
        GPSPI2.misc.cs0_dis = 1;
        cs_gpio = true;
    }
    gpio_set_level(PIN_EPD_DC, dc);
    gpio_set_level(PIN_EPD_CS, 0);
    GPSPI2.user.usr_mosi = 1;
    GPSPI2.user.usr_miso = 0;
    for (size_t o = 0; o < n; o += 64) {
        size_t k = n - o < 64 ? n - o : 64;
        uint32_t w[16] = {0};
        memcpy(w, d + o, k);
        for (size_t i = 0; i < (k + 3) / 4; i++)
            GPSPI2.data_buf[i] = w[i];
        GPSPI2.ms_dlen.ms_data_bitlen = k * 8 - 1;
        GPSPI2.cmd.usr = 1;
        while (GPSPI2.cmd.usr) {
        }
    }
    gpio_set_level(PIN_EPD_CS, 1);
}
#else
static void tx(int dc, const uint8_t *d, size_t n)
{
    gpio_set_level(PIN_EPD_DC, dc);
    spi_transaction_t t = {.length = n * 8, .tx_buffer = d};
    spi_device_polling_transmit(spi, &t);
}
#endif

static void cmd(uint8_t c, const uint8_t *data, size_t n)
{
    tx(0, &c, 1);
    if (n)
        tx(1, data, n);
}
#define CMD(c, ...)                                         \
    do {                                                    \
        static const uint8_t d_[] = {__VA_ARGS__};          \
        cmd((c), d_, sizeof d_);                            \
    } while (0)

static bool wait_idle(void)
{
    int64_t t0 = esp_timer_get_time();
    while (gpio_get_level(PIN_EPD_BUSY)) {
        if (esp_timer_get_time() - t0 > 10 * 1000000) { /* report 8.4: a display fault, never a hang */
            ESP_LOGE(TAG, "BUSY timeout");
            return false;
        }
        esp_task_wdt_reset();
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    return true;
}

static void to_panel(const fb_t *fb, uint8_t *ram)
{ /* landscape (x, y) -> panel row x, column 127 - y; panel bit 1 = white */
    memset(ram, 0xFF, ROW_BYTES * ROWS);
    for (int x = 0; x < FB_W; x++)
        for (int y = 0; y < FB_H; y++) {
            int fx = EPD_FLIP ? FB_W - 1 - x : x, fy = EPD_FLIP ? FB_H - 1 - y : y;
            if (fb->px[(fy * FB_W + fx) >> 3] & (0x80 >> (fx & 7))) {
                int col = 127 - y;
                ram[x * ROW_BYTES + (col >> 3)] &= (uint8_t)~(0x80 >> (col & 7));
            }
        }
}

static void write_ram(uint8_t which, const uint8_t *ram)
{
    CMD(0x4E, 0x01);
    CMD(0x4F, 0x00, 0x00);
    cmd(which, ram, ROW_BYTES * ROWS);
}

bool epd_show(const fb_t *fb, const fb_t *prev, bool full)
{
    static uint8_t ram[ROW_BYTES * ROWS];
#ifdef SIM /* Velxio reads an uploaded LUT (0x32) as an inverted greyscale panel: full refreshes only */
    full = true;
#endif
    gpio_set_level(PIN_VEXT, 1);
    vTaskDelay(pdMS_TO_TICKS(10));
#ifdef BOARD_REVB
    bus_up();
#endif
    gpio_set_level(PIN_EPD_RST, 0);
    vTaskDelay(pdMS_TO_TICKS(10));
    gpio_set_level(PIN_EPD_RST, 1);
    vTaskDelay(pdMS_TO_TICKS(10));
    bool ok = wait_idle();
    if (ok) {
        cmd(0x12, NULL, 0); /* software reset */
        ok = wait_idle();
    }
    if (ok) {
        CMD(0x01, 0x27, 0x01, 0x00);       /* 296 gate lines */
        CMD(0x11, 0x03);                   /* X+, Y+ */
        CMD(0x44, 0x01, 0x10);             /* RAM X bytes 1..16 (panel offset) */
        CMD(0x45, 0x00, 0x00, 0x27, 0x01); /* RAM Y 0..295 */
        CMD(0x18, 0x80);                   /* internal temperature sensor */
        if (full) {
            CMD(0x3C, 0x05);
            to_panel(fb, ram);
            write_ram(0x24, ram);
            write_ram(0x26, ram);
            CMD(0x22, 0xF7); /* load the temperature-matched OTP waveform */
        } else {
            CMD(0x3C, 0x60);
            CMD(0x04, 0x41, 0x00, 0x32);
            cmd(0x32, LUT_PARTIAL, sizeof LUT_PARTIAL);
            to_panel(prev, ram);
            write_ram(0x26, ram); /* the old image: the waveform drives only changed pixels */
            to_panel(fb, ram);
            write_ram(0x24, ram);
            CMD(0x22, 0xCF);
        }
        cmd(0x20, NULL, 0);
        ok = wait_idle();
        CMD(0x10, 0x01); /* deep sleep */
    }
    vTaskDelay(pdMS_TO_TICKS(5));
#ifdef BOARD_REVB
    bus_down(); /* lines low before the supply goes */
#endif
    gpio_set_level(PIN_VEXT, 0);
    return ok;
}
