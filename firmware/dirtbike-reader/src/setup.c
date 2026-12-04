#include "setup.h"

#include <stdio.h>
#include <string.h>

#include "board.h"
#include "display.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_netif.h"
#include "esp_random.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lwip/sockets.h"
#include "power.h"
#include "store.h"

static const char *TAG = "setup";
static volatile enum { RUN, RESTART } outcome = RUN;

static const char *reset_name(int r)
{
    static const char *const N[] = {"unknown", "power-on", "external", "software", "panic", "interrupt watchdog",
                                    "task watchdog", "other watchdog", "deep-sleep wake", "brown-out", "SDIO",
                                    "USB", "JTAG", "eFuse", "power glitch", "CPU lockup"};
    return r >= 0 && r < (int)(sizeof N / sizeof N[0]) ? N[r] : "?";
}

static esp_err_t page(httpd_req_t *req, const char *notice)
{
    static char html[4096];
    pairing_t p;
    bool paired = store_load_pairing(&p);
    int n = snprintf(html, sizeof html,
        "<!doctype html><meta name=viewport content='width=device-width'><title>Dirt bike reader</title>"
        "<style>body{font:18px sans-serif;margin:1em}input,button{font-size:1.4em;margin:.3em 0}</style>"
        "<h1>Dirt bike reader</h1>%s%s%s"
        "<h2>Pair with the pump</h2><ol><li>On the pump, open the Pair Device screen (Bluetooth settings)."
        "<li>Type the 6 digits it shows and press Pair.<li>Watch the reader's screen: it restarts and pairs.</ol>"
        "<form method=post action=/pair><input name=code inputmode=numeric pattern='[0-9]{6}' maxlength=6 "
        "required placeholder='6-digit code'><br><button>Pair</button></form>"
        "<h2>Units</h2><form method=post action=/units><label><input type=radio name=u value=mmol %s> mmol/L</label> "
        "<label><input type=radio name=u value=mgdl %s> mg/dL</label><br><button>Save</button></form>"
        "<h2>Status</h2><p>Pump: %s",
        notice ? "<p><b>" : "", notice ? notice : "", notice ? "</b>" : "", store_mmol() ? "checked" : "",
        store_mmol() ? "" : "checked", paired ? "paired" : "not paired");
    if (paired)
        n += snprintf(html + n, sizeof html - n, ", address %02x:%02x:%02x:%02x:%02x:%02x, serial %lu, API %u.%u",
                      p.addr[5], p.addr[4], p.addr[3], p.addr[2], p.addr[1], p.addr[0], (unsigned long)p.serial,
                      p.api_major, p.api_minor);
    n += snprintf(html + n, sizeof html - n, "<br>Battery: %d mV<h3>Last resets</h3><ol>", power_vbat_mv());
    reset_entry_t r[RESET_RING];
    int count = store_resets(r);
    for (int i = 0; i < count && n < (int)sizeof html - 200; i++)
        n += snprintf(html + n, sizeof html - n, "<li>%s after %lu s", reset_name(r[i].reason),
                      (unsigned long)r[i].uptime_s);
    snprintf(html + n, sizeof html - n,
             "</ol><h2>Forget pump</h2><p>Erases the pairing and the Bluetooth bond. Also remove the reader on the pump"
             " (Paired Devices).<form method=post action=/forget><button>Forget pump</button></form>");
    httpd_resp_set_type(req, "text/html");
    return httpd_resp_sendstr(req, html);
}

static bool form_value(httpd_req_t *req, const char *key, char *out, size_t len)
{
    char body[128];
    int n = httpd_req_recv(req, body, sizeof body - 1);
    if (n <= 0)
        return false;
    body[n] = 0;
    return httpd_query_key_value(body, key, out, len) == ESP_OK;
}

static esp_err_t h_root(httpd_req_t *req) { return page(req, NULL); }

static esp_err_t h_pair(httpd_req_t *req)
{
    char code[8] = {0};
    bool ok = form_value(req, "code", code, sizeof code) && strlen(code) == 6;
    for (int i = 0; ok && i < 6; i++)
        ok = code[i] >= '0' && code[i] <= '9';
    if (!ok)
        return page(req, "The code must be the 6 digits the pump shows.");
    rtc_set_code(code); /* RTC memory: survives the restart, erased once used */
    outcome = RESTART;
    return page(req, "Code received. Wi-Fi turns off now; the reader restarts and pairs. Watch its screen.");
}

static esp_err_t h_units(httpd_req_t *req)
{
    char u[8] = {0};
    if (form_value(req, "u", u, sizeof u))
        store_set_mmol(strcmp(u, "mgdl") != 0);
    return page(req, "Units saved.");
}

static esp_err_t h_forget(httpd_req_t *req)
{
    store_forget(true);
    return page(req, "Pump forgotten. Remove the reader from the pump's paired devices too.");
}

static esp_err_t h_redirect(httpd_req_t *req, httpd_err_code_t err)
{
    (void)err; /* captive portal: everything else goes to the page */
    httpd_resp_set_status(req, "302 Found");
    httpd_resp_set_hdr(req, "Location", "http://192.168.4.1/");
    return httpd_resp_send(req, NULL, 0);
}

/* Minimal captive DNS: answer every A query with the AP address. */
static void dns_task(void *arg)
{
    (void)arg;
    int s = socket(AF_INET, SOCK_DGRAM, 0);
    struct sockaddr_in a = {.sin_family = AF_INET, .sin_port = htons(53), .sin_addr.s_addr = htonl(INADDR_ANY)};
    if (s < 0 || bind(s, (struct sockaddr *)&a, sizeof a) < 0) {
        ESP_LOGE(TAG, "dns bind failed");
        vTaskDelete(NULL);
    }
    uint8_t b[512];
    for (;;) {
        struct sockaddr_in from;
        socklen_t fl = sizeof from;
        int n = recvfrom(s, b, sizeof b - 16, 0, (struct sockaddr *)&from, &fl);
        if (n < 12 || (b[2] & 0x80))
            continue;
        b[2] = 0x81; /* response, recursion desired */
        b[3] = 0x80;
        b[6] = 0, b[7] = 1; /* one answer */
        b[8] = b[9] = b[10] = b[11] = 0;
        static const uint8_t ans[] = {0xC0, 0x0C, 0, 1, 0, 1, 0, 0, 0, 60, 0, 4, 192, 168, 4, 1};
        memcpy(b + n, ans, sizeof ans);
        sendto(s, b, n + sizeof ans, 0, (struct sockaddr *)&from, fl);
    }
}

void setup_run(void)
{
    char ssid[20], pass[9];
    uint8_t mac[6];
    esp_read_mac(mac, ESP_MAC_WIFI_SOFTAP);
    snprintf(ssid, sizeof ssid, "DIRTBIKE-%02X%02X", mac[4], mac[5]);
    snprintf(pass, sizeof pass, "%08lu", (unsigned long)(esp_random() % 100000000)); /* new every setup boot */
    char l2[32], l3[32];
    snprintf(l2, sizeof l2, "WIFI %s", ssid);
    snprintf(l3, sizeof l3, "PASS %s", pass);
    display_message("SETUP WIFI", l2, l3);
    ESP_LOGI(TAG, "soft AP %s", ssid);

    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_ap();
    wifi_init_config_t wc = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&wc));
    wifi_config_t ap = {.ap = {.channel = 6, .max_connection = 1, .authmode = WIFI_AUTH_WPA2_PSK}};
    memcpy(ap.ap.ssid, ssid, strlen(ssid));
    ap.ap.ssid_len = (uint8_t)strlen(ssid);
    memcpy(ap.ap.password, pass, 8);
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_AP));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &ap));
    ESP_ERROR_CHECK(esp_wifi_start());

    httpd_handle_t srv = NULL;
    httpd_config_t hc = HTTPD_DEFAULT_CONFIG();
    hc.max_uri_handlers = 6;
    if (httpd_start(&srv, &hc) == ESP_OK) {
        httpd_uri_t u[] = {{.uri = "/", .method = HTTP_GET, .handler = h_root},
                           {.uri = "/pair", .method = HTTP_POST, .handler = h_pair},
                           {.uri = "/units", .method = HTTP_POST, .handler = h_units},
                           {.uri = "/forget", .method = HTTP_POST, .handler = h_forget}};
        for (size_t i = 0; i < sizeof u / sizeof u[0]; i++)
            httpd_register_uri_handler(srv, &u[i]);
        httpd_register_err_handler(srv, HTTPD_404_NOT_FOUND, h_redirect);
    }
    xTaskCreate(dns_task, "dns", 3072, NULL, 3, NULL);

    int64_t t0 = esp_timer_get_time();
    while (outcome == RUN && esp_timer_get_time() - t0 < (int64_t)SETUP_TIMEOUT_MS * 1000)
        vTaskDelay(pdMS_TO_TICKS(200));

    vTaskDelay(pdMS_TO_TICKS(1500)); /* let the confirmation page reach the phone */
    if (srv)
        httpd_stop(srv);
    esp_wifi_stop();
    esp_wifi_deinit();

    pairing_t p;
    bool paired = store_load_pairing(&p);
    if (outcome == RESTART || paired) {
        display_message("NO DATA", outcome == RESTART ? "PAIRING NEXT" : "SETUP CLOSED", NULL);
        esp_restart();
    }
    display_message("NOT PAIRED", "HOLD BUTTON", "AT POWER-ON");
    power_deep_sleep(0); /* wake on the button only */
}
