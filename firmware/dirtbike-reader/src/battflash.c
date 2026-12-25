/* The log lives in the last BATT_LOG_SECTORS of the ota_0 slot, which nothing uses (the reader has
 * no OTA update). That keeps the partition table, and so NVS with the pairing, untouched.
 * shortcut: an OTA image over 2.875 MB would overwrite it; give the log its own partition when OTA
 * is added. */
#include "battflash.h"

#include <stdio.h>

#include "board.h"
#include "driver/usb_serial_jtag.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_partition.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "hal/usb_serial_jtag_ll.h"
#ifdef BOARD_REVB
#include "revb.h"
#endif

#define DUMP_SLICE 32 /* rows per loop pass: about 150 ms of the 115200 baud UART console */

static const char *TAG = "battlog";
static const esp_partition_t *part;
static uint32_t base;
static battlog_t blog;
static uint32_t dump_at, dump_end;
static int dumped = -1; /* rows printed so far, -1: no dump running */

static bool io_read(uint32_t off, void *buf, size_t len) { return esp_partition_read(part, base + off, buf, len) == ESP_OK; }
static bool io_write(uint32_t off, const void *buf, size_t len)
{
    return esp_partition_write(part, base + off, buf, len) == ESP_OK;
}
static bool io_erase(uint32_t off, size_t len) { return esp_partition_erase_range(part, base + off, len) == ESP_OK; }
static const battlog_io_t IO = {io_read, io_write, io_erase};

void battflash_init(void)
{
    part = esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_OTA_0, NULL);
    if (!part || part == esp_ota_get_running_partition()) { /* the simulator's table has no ota_0 */
        ESP_LOGW(TAG, "no free flash area: battery log off");
        part = NULL;
        return;
    }
    base = part->size - BATT_LOG_SECTORS * BATTLOG_SECTOR;
    int64_t t0 = esp_timer_get_time();
    if (!battlog_open(&blog, &IO, BATT_LOG_SECTORS)) {
        ESP_LOGE(TAG, "flash read failed: battery log off");
        part = NULL;
        return;
    }
    ESP_LOGI(TAG, "next record %lu, room for %lu, scan %lld ms", (unsigned long)blog.next, (unsigned long)blog.cap,
             (esp_timer_get_time() - t0) / 1000);
}

static bool usb_present(void)
{
#ifdef BOARD_REVB
    return revb_usb_present();
#else
    return usb_serial_jtag_is_connected(); /* a computer: Rev A cannot see a plain charger */
#endif
}

void battflash_event(enum battlog_event ev, int mv, int pct, bool link, uint32_t pump_s)
{
    if (!part)
        return;
    battlog_rec_t r = {.uptime_s = (uint32_t)(esp_timer_get_time() / 1000000), .pump_s = pump_s,
                       .mv = mv > 0 ? (uint16_t)mv : 0, .pct = pct < 0 ? 0xFF : (uint8_t)pct, .event = ev,
                       .charger = BATTLOG_CHG_UNKNOWN, .usb = usb_present(), .link = link,
                       .reset = ev == BL_BOOT ? (uint8_t)esp_reset_reason() : 0};
#ifdef BOARD_REVB
    r.charger = revb_charger();
#endif
    if (!battlog_append(&blog, &r))
        ESP_LOGE(TAG, "record not written");
}

void battflash_sample(int mv, int pct, bool link, uint32_t pump_s)
{
    static int n;
    static bool last_usb;
    bool usb = usb_present();
    enum battlog_event ev = n == 0 ? BL_BOOT : usb != last_usb ? BL_USB : BL_PERIODIC;
    if (ev != BL_PERIODIC || n % BATT_LOG_EVERY == 0)
        battflash_event(ev, mv, pct, link, pump_s);
    last_usb = usb;
    n++;
}

bool battflash_poll(void)
{
    static battlog_line_t line;
    uint8_t c;
    if (!part)
        return false;
    /* Straight from the receive FIFO: the console uses this port for output only. */
    while (usb_serial_jtag_ll_rxfifo_data_available() && usb_serial_jtag_ll_read_rxfifo(&c, 1) == 1) {
        enum battlog_cmd cmd = battlog_cmd_feed(&line, (char)c);
        if (cmd == BLC_DUMP) {
            dump_at = battlog_first(&blog);
            dump_end = blog.next;
            dumped = 0;
            puts(BATTLOG_CSV_HEADER);
        } else if (cmd == BLC_CLEAR) {
            dumped = -1;
            puts(battlog_clear(&blog) ? "batlog cleared" : "batlog clear FAILED");
        }
    }
    if (dumped < 0)
        return false;
    for (int i = 0; i < DUMP_SLICE && dump_at < dump_end; i++, dump_at++) {
        battlog_rec_t r;
        char row[BATTLOG_CSV_MAX];
        if (!battlog_read(&blog, dump_at, &r))
            continue;
        battlog_csv(&r, row, sizeof row);
        puts(row);
        dumped++;
    }
    if (dump_at >= dump_end) {
        printf("batlog end, %d records\n", dumped);
        dumped = -1;
    }
    return dumped >= 0;
}
