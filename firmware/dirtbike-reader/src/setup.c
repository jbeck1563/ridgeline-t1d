#include "setup.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "board.h"
#ifdef BOARD_REVB
#include "revb.h"
#endif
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
#include "policy.h"
#include "ridelog.h"
#include "power.h"
#include "stats.h"
#include "store.h"
#include "upload.h"
#include "view.h"

static const char *TAG = "setup";
static volatile enum { RUN, RESTART } outcome = RUN;
static volatile bool upload_req;
static char upload_msg[160]; /* the last upload's result, for the page */

static const char *reset_name(int r)
{
    static const char *const N[] = {"unknown", "power-on", "external", "software", "panic", "interrupt watchdog",
                                    "task watchdog", "other watchdog", "deep-sleep wake", "brown-out", "SDIO",
                                    "USB", "JTAG", "eFuse", "power glitch", "CPU lockup"};
    return r >= 0 && r < (int)(sizeof N / sizeof N[0]) ? N[r] : "?";
}

/* Bounded append: a long page is cut short, never written past the buffer. */
static int add(char *b, int n, size_t cap, const char *fmt, ...)
{
    if (n < 0 || (size_t)n >= cap - 1)
        return n;
    va_list ap;
    va_start(ap, fmt);
    int k = vsnprintf(b + n, cap - (size_t)n, fmt, ap);
    va_end(ap);
    return k < 0 ? n : (size_t)(n + k) >= cap ? (int)cap - 1 : n + k;
}

static void fmt_glucose(char *out, size_t len, int mgdl, bool mmol)
{
    int t = mmol_tenths(mgdl);
    if (mmol)
        snprintf(out, len, "%d.%d", t / 10, t % 10);
    else
        snprintf(out, len, "%d", mgdl);
}

/* For values the user typed (Wi-Fi name, address): never raw into the page. */
static const char *esc(const char *in, char *out, size_t cap)
{
    size_t o = 0;
    for (; *in && o + 7 < cap; in++) {
        const char *r = *in == '<' ? "&lt;" : *in == '>' ? "&gt;" : *in == '&' ? "&amp;" : *in == '\'' ? "&#39;"
                      : *in == '"' ? "&quot;" : NULL;
        if (r) {
            strcpy(out + o, r);
            o += strlen(r);
        } else {
            out[o++] = *in;
        }
    }
    out[o] = 0;
    return out;
}

static esp_err_t page(httpd_req_t *req, const char *notice)
{
    static char html[12288];
    const size_t cap = sizeof html;
    pairing_t p;
    bool paired = store_load_pairing(&p), mmol = store_mmol(), holdup = store_holdup();
    char low[8];
    fmt_glucose(low, sizeof low, store_low_mgdl(), mmol);
    int n = add(html, 0, cap,
        "<!doctype html><meta name=viewport content='width=device-width'><title>Dirt bike reader</title>"
        "<style>body{font:18px sans-serif;margin:1em}input,button{font-size:1.4em;margin:.3em 0}"
        "small{color:#555}</style>"
        "<h1>Dirt bike reader</h1>%s%s%s"
        "<h2>Pair with the pump</h2><ol><li>On the pump, open the Pair Device screen (Bluetooth settings)."
        "<li>Type the 6 digits it shows and press Pair.<li>Watch the reader's screen: it restarts and pairs.</ol>"
        "<p><b>Note:</b> pressing Pair restarts the reader and turns its Wi-Fi off, so your phone disconnects from "
        "this page at once. That is expected: follow the pairing on the reader's screen.</p>"
        "<form method=post action=/pair><input name=code inputmode=numeric pattern='[0-9]{6}' maxlength=6 "
        "required placeholder='6-digit code'><br><button>Pair</button></form>"
        "<h2>Units</h2><form method=post action=/units><label><input type=radio name=u value=mmol %s> mmol/L</label> "
        "<label><input type=radio name=u value=mgdl %s> mg/dL</label><br><button>Save</button></form>",
        notice ? "<p><b>" : "", notice ? notice : "", notice ? "</b>" : "", mmol ? "checked" : "", mmol ? "" : "checked");
    n = add(html, n, cap,
        "<h2>Low glucose screen</h2><p>At or below this value the whole screen turns black (white digits), "
        "as it does for LO and for the pump's own low alert. Display only: the pump and CGM alarms stay primary."
        "<form method=post action=/low><input name=v inputmode=decimal size=5 value='%s'> %s "
        "<button>Save</button></form><small>Range %s to %s.</small>",
        low, mmol ? "mmol/L" : "mg/dL", mmol ? "3.0" : "54", mmol ? "6.0" : "108");

    int pin = power_vbat_pin_mv(), mv = power_vbat_mv(), sc = power_vbat_scale_milli();
    n = add(html, n, cap,
        "<h2>Battery</h2><p>%d mV, about %d %% (rough: it reads low with Wi-Fi on and in the cold). "
        "Scale %d.%03d (nominal %d.%03d), measured %d mV."
        "<p>Calibrate: measure the battery at the board's battery connector with a multimeter while this page "
        "is open, type the reading in millivolts and save. Repeat once to check."
        "<form method=post action=/vcal><input name=mv inputmode=numeric size=5 placeholder='e.g. 3952'> mV "
        "<button>Calibrate</button></form>",
        mv, batt_percent(mv), sc / 1000, sc % 1000, VBAT_SCALE_MILLI / 1000, VBAT_SCALE_MILLI % 1000, pin);
#ifdef BOARD_REVB
    char chg[96];
    revb_charge_text(chg, sizeof chg);
    n = add(html, n, cap, "<p>%s", chg);
#endif
    n = add(html, n, cap,
        "<h2>Hold-up supercap</h2><p>Tick only if the hold-up of hardware/holdup/README.md is fitted. "
        "With it, losing the battery draws NO DATA, POWER LOST before the screen freezes. Without the "
        "hardware, ticking it makes the reader stop at once.<p>Battery side (GPIO%d): <b>%s</b>"
        "<form method=post action=/holdup><label><input type=checkbox name=on value=1 %s> fitted</label> "
        "<button>Save</button></form>",
        PIN_HOLDUP_SENSE, power_battery_present() ? "present" : "absent", holdup ? "checked" : "");

    n = add(html, n, cap, "<h2>Status</h2><p>Pump: %s", paired ? "paired" : "not paired");
    if (paired)
        n = add(html, n, cap, ", address %02x:%02x:%02x:%02x:%02x:%02x, serial %lu, API %u.%u", p.addr[5],
                p.addr[4], p.addr[3], p.addr[2], p.addr[1], p.addr[0], (unsigned long)p.serial, p.api_major,
                p.api_minor);
    ride_stats_t rs;
    char line[240];
    if (store_last_ride(&rs)) {
        stats_format(&rs, line, sizeof line);
        n = add(html, n, cap, "<h3>Last ride</h3><p>%s.<br><small>RSSI: the pump's signal at the reader, -60 strong, "
                              "-90 weak. Gaps: the link was down that long.</small>", line);
    }
    static upload_cfg_t uc; /* off the httpd task's stack, as the escaped copies */
    static char e_ssid[200], e_url[800];
    bool up_on = store_upload_cfg(&uc);
    int queued = store_queue_count();
    n = add(html, n, cap,
        "<h2>Ride log upload</h2><p>%d ride%s waiting (the reader keeps the newest %d). Rides go to Ridgeline only "
        "from this setup mode, over your home Wi-Fi; a ride leaves the reader only after Ridgeline confirms it."
        "%s%s%s",
        queued, queued == 1 ? "" : "s", RIDE_QUEUE, upload_msg[0] ? "<p>Last upload: <b>" : "",
        esc(upload_msg, e_url, sizeof e_url), upload_msg[0] ? "</b>" : ""); /* names the Wi-Fi and address */
    if (up_on)
        n = add(html, n, cap,
            "<form method=post action=/upload><button>Upload now</button></form><small>The reader leaves this Wi-Fi "
            "for up to a minute; reconnect to it and reload this page to see the result.</small>");
    n = add(html, n, cap,
        "<form method=post action=/upcfg><label>Home Wi-Fi name<br><input name=ssid maxlength=32 value='%s'></label>"
        "<br><label>Wi-Fi password%s<br><input name=pass type=password maxlength=63></label>"
        "<br><label>Ridgeline address<br><input name=url type=url maxlength=128 size=30 value='%s' "
        "placeholder='https://ridgeline.example/reader/rides'></label>"
        "<br><label>Upload token (OMNI_READER_TOKEN)%s<br><input name=token type=password maxlength=128></label>"
        "<br><button>Save</button></form><small>Empty Wi-Fi name: upload off, settings erased. Empty password or "
        "token: the saved one is kept.</small>",
        esc(uc.ssid, e_ssid, sizeof e_ssid), up_on && uc.pass[0] ? " (saved)" : "", esc(uc.url, e_url, sizeof e_url),
        up_on ? " (saved)" : "");
    memset(&uc, 0, sizeof uc);

    n = add(html, n, cap, "<h3>Last resets</h3><ol>");
    reset_entry_t r[RESET_RING];
    int count = store_resets(r);
    for (int i = 0; i < count; i++)
        n = add(html, n, cap, "<li>%s after %lu s", reset_name(r[i].reason), (unsigned long)r[i].uptime_s);
    add(html, n, cap,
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

/* The whole urlencoded body (up to cap - 1 bytes); false if it is bigger or broken. */
static bool form_body(httpd_req_t *req, char *body, size_t cap)
{
    if (req->content_len >= cap)
        return false;
    size_t got = 0;
    while (got < req->content_len) {
        int k = httpd_req_recv(req, body + got, req->content_len - got);
        if (k <= 0)
            return false;
        got += (size_t)k;
    }
    body[got] = 0;
    return true;
}

/* One decoded form value into dst; false if it does not fit (encoded values are up to 3x longer,
 * so they are decoded in a larger buffer first). A missing or malformed value is "". */
static bool field(const char *body, const char *key, char *dst, size_t cap)
{
    static char v[400];
    if (httpd_query_key_value(body, key, v, sizeof v) != ESP_OK || !form_decode(v))
        v[0] = 0;
    size_t len = strlen(v);
    bool fit = len < cap;
    memcpy(dst, v, fit ? len + 1 : 1);
    if (!fit)
        dst[0] = 0;
    memset(v, 0, sizeof v);
    return fit;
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

/* "3.9" or "3,9" (form-encoded as "3%2C9", from a comma-decimal keyboard) -> 39 tenths;
 * "70" -> 700. At most one decimal. -1 if not a number. */
static int parse_tenths(const char *v)
{
    int t = 0, digits = 0, frac = -1;
    for (; *v; v++) {
        bool comma = v[0] == '%' && v[1] == '2' && (v[2] == 'C' || v[2] == 'c');
        if (*v >= '0' && *v <= '9' && frac < 1 && digits < 5) {
            t = t * 10 + (*v - '0');
            digits++;
            if (frac == 0)
                frac = 1;
        } else if ((*v == '.' || comma) && frac < 0) {
            frac = 0;
            v += comma ? 2 : 0;
        } else {
            return -1;
        }
    }
    return digits ? (frac == 1 ? t : t * 10) : -1;
}

static esp_err_t h_low(httpd_req_t *req)
{
    char v[12] = {0};
    bool mmol = store_mmol();
    int t = form_value(req, "v", v, sizeof v) ? parse_tenths(v) : -1;
    if (t < 0)
        return page(req, mmol ? "Not saved: type a number like 3.9." : "Not saved: type a number like 70.");
    int mgdl = mmol ? (t * 18 + 5) / 10 : (t + 5) / 10;
    if (mgdl < LOW_MIN_MGDL || mgdl > LOW_MAX_MGDL)
        return page(req, "Not saved: the value is outside the range.");
    store_set_low_mgdl(mgdl);
    return page(req, "Low glucose threshold saved.");
}

static esp_err_t h_vcal(httpd_req_t *req)
{
    char v[12] = {0};
    int meter = form_value(req, "mv", v, sizeof v) ? atoi(v) : 0, pin = power_vbat_pin_mv();
    int sc = pin > 0 ? (int)((int64_t)meter * 1000 / pin) : 0;
    if (meter < 2500 || meter > 4500 || sc < VBAT_SCALE_MIN_MILLI || sc > VBAT_SCALE_MAX_MILLI)
        return page(req, "Not saved: type the meter reading in millivolts (e.g. 3952). A scale outside 4.0-6.0 "
                         "means a wrong reading or a wiring fault.");
    store_set_vbat_scale_milli(sc);
    power_set_vbat_scale_milli(sc);
    return page(req, "Battery scale saved. Measure again and compare with the value above.");
}

static esp_err_t h_holdup(httpd_req_t *req)
{
    char v[4] = {0};
    bool on = form_value(req, "on", v, sizeof v) && v[0] == '1';
    store_set_holdup(on);
    return page(req, on ? "Hold-up marked fitted. Pull the battery on the bench to check: the screen must show "
                          "NO DATA, POWER LOST."
                        : "Hold-up marked not fitted.");
}

static esp_err_t h_upcfg(httpd_req_t *req)
{
    static char body[1536];
    static upload_cfg_t c, old;
    if (!form_body(req, body, sizeof body))
        return page(req, "Not saved: the form was too long.");
    memset(&c, 0, sizeof c);
    bool fit = field(body, "ssid", c.ssid, sizeof c.ssid);
    fit &= field(body, "pass", c.pass, sizeof c.pass);
    fit &= field(body, "url", c.url, sizeof c.url);
    fit &= field(body, "token", c.token, sizeof c.token);
    memset(body, 0, sizeof body);
    if (fit && !c.ssid[0]) {
        store_set_upload_cfg(&c);
        return page(req, "Upload turned off; the Wi-Fi password and token are erased.");
    }
    store_upload_cfg(&old); /* empty password or token: keep the saved one */
    if (!c.pass[0] && !strcmp(old.ssid, c.ssid))
        memcpy(c.pass, old.pass, sizeof c.pass);
    if (!c.token[0])
        memcpy(c.token, old.token, sizeof c.token);
    memset(&old, 0, sizeof old);
    const char *why = fit ? upload_cfg_check(c.ssid, c.pass, c.url, c.token) : "a value is too long.";
    if (!why)
        store_set_upload_cfg(&c);
    memset(&c, 0, sizeof c);
    if (why) {
        static char notice[200];
        snprintf(notice, sizeof notice, "Not saved: %s", why);
        return page(req, notice);
    }
    return page(req, "Upload settings saved.");
}

static esp_err_t h_upload(httpd_req_t *req)
{
    upload_req = true;
    return page(req, "Uploading now: this Wi-Fi goes away for up to a minute. Reconnect to it, then reload this page.");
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

static void ap_start(wifi_config_t *ap)
{
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_AP));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, ap));
    ESP_ERROR_CHECK(esp_wifi_start());
}

/* Wi-Fi initialised, access point down: send the queue, show the result, then the setup screen. */
static void upload_now(const char *l2, const char *l3)
{
    char what[24];
    snprintf(what, sizeof what, "%d RIDES", store_queue_count());
    display_message("UPLOADING", what, NULL);
    esp_wifi_stop();
    int queued = store_queue_count(), sent = upload_rides(upload_msg, sizeof upload_msg);
    snprintf(what, sizeof what, "SENT %d OF %d", sent, queued);
    display_message(sent == queued ? "UPLOAD OK" : "UPLOAD FAILED", what, NULL);
    vTaskDelay(pdMS_TO_TICKS(3000));
    display_message("SETUP WIFI", l2, l3);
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
    esp_netif_create_default_wifi_sta(); /* ride upload (G18) */
    wifi_init_config_t wc = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&wc));
    esp_wifi_set_storage(WIFI_STORAGE_RAM); /* the home Wi-Fi password stays in our NVS key only */
    static wifi_config_t ap = {.ap = {.channel = 6, .max_connection = 1, .authmode = WIFI_AUTH_WPA2_PSK}};
    memcpy(ap.ap.ssid, ssid, strlen(ssid));
    ap.ap.ssid_len = (uint8_t)strlen(ssid);
    memcpy(ap.ap.password, pass, 8);

    /* G18: rides waiting and upload set up: send them first, before the access point opens. */
    upload_cfg_t uc;
    if (store_upload_cfg(&uc) && store_queue_count() > 0)
        upload_now(l2, l3);
    memset(&uc, 0, sizeof uc);
    ap_start(&ap);

    httpd_handle_t srv = NULL;
    httpd_config_t hc = HTTPD_DEFAULT_CONFIG();
    hc.max_uri_handlers = 12;
    hc.stack_size = 6144; /* the page handler formats the ride summary on its stack */
    if (httpd_start(&srv, &hc) == ESP_OK) {
        httpd_uri_t u[] = {{.uri = "/", .method = HTTP_GET, .handler = h_root},
                           {.uri = "/pair", .method = HTTP_POST, .handler = h_pair},
                           {.uri = "/units", .method = HTTP_POST, .handler = h_units},
                           {.uri = "/low", .method = HTTP_POST, .handler = h_low},
                           {.uri = "/vcal", .method = HTTP_POST, .handler = h_vcal},
                           {.uri = "/holdup", .method = HTTP_POST, .handler = h_holdup},
                           {.uri = "/forget", .method = HTTP_POST, .handler = h_forget},
                           {.uri = "/upcfg", .method = HTTP_POST, .handler = h_upcfg},
                           {.uri = "/upload", .method = HTTP_POST, .handler = h_upload}};
        for (size_t i = 0; i < sizeof u / sizeof u[0]; i++)
            httpd_register_uri_handler(srv, &u[i]);
        httpd_register_err_handler(srv, HTTPD_404_NOT_FOUND, h_redirect);
    }
    xTaskCreate(dns_task, "dns", 3072, NULL, 3, NULL);

    int64_t t0 = esp_timer_get_time();
    while (outcome == RUN && esp_timer_get_time() - t0 < (int64_t)SETUP_TIMEOUT_MS * 1000) {
        vTaskDelay(pdMS_TO_TICKS(200));
        if (upload_req) {
            vTaskDelay(pdMS_TO_TICKS(1500)); /* let the "uploading now" page reach the phone */
            upload_now(l2, l3);
            upload_req = false;
            ap_start(&ap);
            t0 = esp_timer_get_time(); /* the full setup time again from here */
        }
    }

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
