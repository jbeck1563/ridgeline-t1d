/* Ride log upload (moonshot G18). Setup boot only: Bluetooth never starts in that boot, so the
 * pump link and the riding screen are never touched. Joins the home Wi-Fi as a station, posts
 * each queued ride (oldest first) to Ridgeline, and drops a ride from the queue only when the
 * server answers 200/201 with that ride's id in the body: a captive portal's or a proxy's 200
 * page keeps the ride for the next try. The random ride id makes a repeat a no-op server-side. */
#include "upload.h"

#include <stdio.h>
#include <string.h>

#include "esp_app_desc.h"
#include "esp_crt_bundle.h"
#include "esp_event.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "ridelog.h"
#include "store.h"

static const char *TAG = "upload";
#define GOT_IP BIT0
#define GAVE_UP BIT1
#define JOIN_TIMEOUT_MS 20000
#define JOIN_RETRIES 3
#define HTTP_TIMEOUT_MS 15000

static EventGroupHandle_t eg;
static int retries;

static void on_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg, (void)data;
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        if (++retries < JOIN_RETRIES)
            esp_wifi_connect();
        else
            xEventGroupSetBits(eg, GAVE_UP);
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        xEventGroupSetBits(eg, GOT_IP);
    }
}

/* POST one body; true only on 200/201 whose answer names the ride. *status gets the HTTP
 * status, or -1 when the server could not be reached. */
static bool post(const upload_cfg_t *c, const char *body, int len, const char *id_field, int *status)
{
    static char auth[140], reply[256];
    esp_http_client_config_t hc = {
        .url = c->url,
        .method = HTTP_METHOD_POST,
        .timeout_ms = HTTP_TIMEOUT_MS,
        .disable_auto_redirect = true, /* a redirect would resend the token elsewhere */
        .crt_bundle_attach = strncmp(c->url, "https://", 8) ? NULL : esp_crt_bundle_attach,
    };
    *status = -1;
    esp_http_client_handle_t h = esp_http_client_init(&hc);
    if (!h)
        return false;
    snprintf(auth, sizeof auth, "Bearer %s", c->token);
    esp_http_client_set_header(h, "Authorization", auth);
    esp_http_client_set_header(h, "Content-Type", "application/json");
    bool ok = false;
    if (esp_http_client_open(h, len) == ESP_OK && esp_http_client_write(h, body, len) == len &&
        esp_http_client_fetch_headers(h) >= 0) {
        *status = esp_http_client_get_status_code(h);
        int n = esp_http_client_read_response(h, reply, sizeof reply - 1);
        reply[n > 0 ? n : 0] = 0;
        ok = (*status == 200 || *status == 201) && strstr(reply, id_field) != NULL;
    }
    esp_http_client_cleanup(h);
    memset(auth, 0, sizeof auth);
    return ok;
}

int upload_rides(char *msg, size_t n)
{
    upload_cfg_t c;
    int queued = store_queue_count(), sent = 0;
    if (!store_upload_cfg(&c)) {
        snprintf(msg, n, "Upload is not set up.");
        return 0;
    }
    if (!queued) {
        snprintf(msg, n, "No rides waiting to upload.");
        return 0;
    }

    if (!eg)
        eg = xEventGroupCreate();
    xEventGroupClearBits(eg, GOT_IP | GAVE_UP);
    retries = 0;
    esp_event_handler_instance_t w, ip;
    esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_event, NULL, &w);
    esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_event, NULL, &ip);
    wifi_config_t sta = {0};
    memcpy(sta.sta.ssid, c.ssid, strlen(c.ssid));
    memcpy(sta.sta.password, c.pass, strlen(c.pass));
    esp_wifi_stop();
    esp_wifi_set_mode(WIFI_MODE_STA);
    esp_wifi_set_config(WIFI_IF_STA, &sta);
    ESP_LOGI(TAG, "joining %s for %d rides", c.ssid, queued);
    esp_wifi_start();
    EventBits_t b = xEventGroupWaitBits(eg, GOT_IP | GAVE_UP, pdFALSE, pdFALSE, pdMS_TO_TICKS(JOIN_TIMEOUT_MS));

    if (!(b & GOT_IP)) {
        snprintf(msg, n, "Could not join the Wi-Fi \"%s\". %d rides kept for the next try.", c.ssid, queued);
    } else {
        uint8_t mac[6];
        char device[13], id[17], id_field[32];
        esp_read_mac(mac, ESP_MAC_WIFI_STA);
        snprintf(device, sizeof device, "%02x%02x%02x%02x%02x%02x", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
        const char *fw = esp_app_get_description()->version;
        static ride_rec_t r;
        static char body[RIDELOG_JSON_MAX];
        int status = 0, slot;
        snprintf(msg, n, "Sent all %d rides.", queued);
        for (int i = 0; i < queued && store_queue_oldest(&r, &slot); i++) {
            int len = ridelog_json(&r, device, fw, body, sizeof body);
            for (int k = 0; k < 8; k++)
                snprintf(id + 2 * k, 3, "%02x", r.id[k]);
            snprintf(id_field, sizeof id_field, "\"id\":\"%s\"", id);
            if (len < 0 || !post(&c, body, len, id_field, &status)) {
                if (status == 401)
                    snprintf(msg, n, "Ridgeline refused the upload token. Sent %d of %d rides.", sent, queued);
                else if (status < 0)
                    snprintf(msg, n, "Could not reach %s. Sent %d of %d rides.", c.url, sent, queued);
                else
                    snprintf(msg, n, "Ridgeline answered HTTP %d. Sent %d of %d rides.", status, sent, queued);
                break;
            }
            store_queue_drop(slot); /* confirmed: only now leaves the reader */
            sent++;
            ESP_LOGI(TAG, "ride %s uploaded", id);
        }
    }
    ESP_LOGI(TAG, "%s", msg);
    esp_event_handler_instance_unregister(WIFI_EVENT, ESP_EVENT_ANY_ID, w);
    esp_event_handler_instance_unregister(IP_EVENT, IP_EVENT_STA_GOT_IP, ip);
    esp_wifi_disconnect();
    esp_wifi_stop();
    memset(&c, 0, sizeof c);
    return sent;
}
