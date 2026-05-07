#include "wifi_driver.h"

#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_log.h"

static const char *TAG = "🌐 wifi_driver 🌐";

#define BIT_STA_CONNECTED   BIT0
#define BIT_STA_FAIL        BIT1

/* ── 底层 ───────────────────────────────────────────────── */
static bool                s_initialized = false;
static EventGroupHandle_t  s_evt_group   = NULL;
static esp_netif_t        *s_netif_sta   = NULL;
static esp_netif_t        *s_netif_ap    = NULL;

/* ── STA 状态 ───────────────────────────────────────────── */
static wifi_sta_state_t    s_sta_state      = WIFI_STA_IDLE;
static wifi_sta_state_t    s_sta_last_error = WIFI_STA_IDLE;
static wifi_sta_cb_t       s_sta_cb         = NULL;
static uint8_t             s_sta_max_retries = 0;
static uint8_t             s_sta_retry_count = 0;
static esp_ip4_addr_t      s_sta_ip         = {0};
static bool                s_sta_stopping   = false;
static bool                s_sta_started    = false;
static wifi_config_t       s_sta_cfg;

/* ── AP 状态 ────────────────────────────────────────────── */
static bool                s_ap_active = false;
static wifi_ap_cb_t        s_ap_cb     = NULL;

/* ── STA 通知 ───────────────────────────────────────────── */
static void sta_notify(wifi_sta_state_t new_state)
{
    s_sta_state = new_state;

    if (new_state == WIFI_STA_CONNECTED) {
        xEventGroupSetBits(s_evt_group, BIT_STA_CONNECTED);
    } else if (new_state == WIFI_STA_FAIL) {
        xEventGroupSetBits(s_evt_group, BIT_STA_FAIL);
    }

    if (s_sta_cb) {
        wifi_sta_event_t evt = {
            .state       = new_state,
            .ip          = s_sta_ip,
            .retry_count = s_sta_retry_count,
        };
        s_sta_cb(&evt);
    }
}

/* ── 互斥：内部停止 AP（供 STA 启动前调用） ──────────────── */
static void ap_stop_internal(void)
{
    if (!s_ap_active) return;

    s_ap_active  = false;
    s_sta_started = false;
    esp_wifi_stop();

    if (s_ap_cb) {
        s_ap_cb(WIFI_AP_STOPPED, 0);
    }
    ESP_LOGI(TAG, "AP stopped (switching to STA)");
}

/* ── 互斥：内部停止 STA（供 AP 启动前调用） ─────────────── */
static void sta_stop_internal(void)
{
    s_sta_stopping   = true;
    s_sta_state     = WIFI_STA_IDLE;
    s_sta_started   = false;
    memset(&s_sta_ip, 0, sizeof(s_sta_ip));
    xEventGroupClearBits(s_evt_group, BIT_STA_CONNECTED | BIT_STA_FAIL);
    esp_wifi_stop();
    ESP_LOGI(TAG, "STA stopped (switching to AP)");
}

/* ── WiFi / IP 事件 ─────────────────────────────────────── */
static void on_wifi_event(void *arg, esp_event_base_t base,
                          int32_t id, void *data)
{
    if (id == WIFI_EVENT_STA_START) {
        s_sta_started = true;
        ESP_LOGI(TAG, "STA started");
        if (s_sta_cfg.sta.ssid[0] != '\0') {
            sta_notify(WIFI_STA_CONNECTING);
            esp_wifi_connect();
        }
        return;
    }

    if (id == WIFI_EVENT_STA_STOP) {
        s_sta_started = false;
        return;
    }

    if (id == WIFI_EVENT_STA_DISCONNECTED) {
        if (s_sta_stopping) return;

        wifi_event_sta_disconnected_t *evt = data;
        wifi_sta_state_t reason_state;

        switch (evt->reason) {
        case WIFI_REASON_NO_AP_FOUND:
        case WIFI_REASON_NO_AP_FOUND_IN_AUTHMODE_THRESHOLD:
        case WIFI_REASON_NO_AP_FOUND_IN_RSSI_THRESHOLD:
            ESP_LOGW(TAG, "STA: SSID not found (reason %d)", evt->reason);
            reason_state = WIFI_STA_SSID_NOT_FOUND;
            break;
        case WIFI_REASON_AUTH_FAIL:
        case WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT:
        case WIFI_REASON_HANDSHAKE_TIMEOUT:
            ESP_LOGW(TAG, "STA: wrong password (reason %d)", evt->reason);
            reason_state = WIFI_STA_WRONG_PASSWORD;
            break;
        default:
            ESP_LOGW(TAG, "STA: disconnected (reason %d)", evt->reason);
            reason_state = WIFI_STA_DISCONNECTED;
            break;
        }

        s_sta_last_error = reason_state;
        sta_notify(reason_state);

        s_sta_retry_count++;
        if (s_sta_max_retries == 0 || s_sta_retry_count < s_sta_max_retries) {
            ESP_LOGI(TAG, "STA: retry %d/%d", s_sta_retry_count,
                     s_sta_max_retries == 0 ? 0 : s_sta_max_retries);
            sta_notify(WIFI_STA_CONNECTING);
            esp_wifi_connect();
        } else {
            ESP_LOGE(TAG, "STA: max retries reached");
            sta_notify(WIFI_STA_FAIL);
        }
        return;
    }

    if (id == WIFI_EVENT_AP_STACONNECTED) {
        wifi_event_ap_staconnected_t *evt = data;
        ESP_LOGI(TAG, "AP: station joined (AID=%d)", evt->aid);
        if (s_ap_cb) {
            s_ap_cb(WIFI_AP_STA_JOINED, evt->aid);
        }
    }

    if (id == WIFI_EVENT_AP_STADISCONNECTED) {
        wifi_event_ap_stadisconnected_t *evt = data;
        ESP_LOGI(TAG, "AP: station left (AID=%d)", evt->aid);
        if (s_ap_cb) {
            s_ap_cb(WIFI_AP_STA_LEFT, evt->aid);
        }
    }
}

static void on_ip_event(void *arg, esp_event_base_t base,
                        int32_t id, void *data)
{
    if (id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t *evt = data;
        s_sta_ip = evt->ip_info.ip;
        s_sta_retry_count = 0;
        ESP_LOGI(TAG, "STA: Got IP " IPSTR, IP2STR(&s_sta_ip));
        sta_notify(WIFI_STA_CONNECTED);
    }

    if (id == IP_EVENT_STA_LOST_IP) {
        ESP_LOGW(TAG, "STA: lost IP");
        memset(&s_sta_ip, 0, sizeof(s_sta_ip));
    }
}

/* ── 底层初始化（只执行一次） ───────────────────────────── */
static void ensure_init(void)
{
    if (s_initialized) return;

    s_evt_group = xEventGroupCreate();
    esp_netif_init();
    esp_event_loop_create_default();

    wifi_init_config_t init_cfg = WIFI_INIT_CONFIG_DEFAULT();
    esp_wifi_init(&init_cfg);

    esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_wifi_event, NULL);
    esp_event_handler_register(IP_EVENT, ESP_EVENT_ANY_ID, on_ip_event, NULL);

    s_initialized = true;
}

/* ── 公共：底层初始化 ───────────────────────────────────── */
void wifi_driver_init(void)
{
    ensure_init();
    ESP_LOGI(TAG, "init done");
}

/* ── 公共：STA 组 ───────────────────────────────────────── */
void wifi_driver_sta_config(const char *ssid, const char *password,
                             uint8_t max_retries, wifi_sta_cb_t on_event)
{
    ensure_init();

    if (!s_netif_sta) {
        s_netif_sta = esp_netif_create_default_wifi_sta();
    }

    s_sta_cb          = on_event;
    s_sta_max_retries = max_retries;

    memset(&s_sta_cfg, 0, sizeof(s_sta_cfg));
    if (ssid) {
        strncpy((char *)s_sta_cfg.sta.ssid, ssid, sizeof(s_sta_cfg.sta.ssid) - 1);
    }
    if (password) {
        strncpy((char *)s_sta_cfg.sta.password, password,
                sizeof(s_sta_cfg.sta.password) - 1);
    }
    s_sta_cfg.sta.threshold.authmode = WIFI_AUTH_WPA2_PSK;
    esp_wifi_set_config(WIFI_IF_STA, &s_sta_cfg);

    ESP_LOGI(TAG, "STA configured (SSID: %s)", s_sta_cfg.sta.ssid);
}

void wifi_driver_sta_connect(void)
{
    ensure_init();

    if (s_ap_active) {
        ap_stop_internal();
    }

    if (!s_netif_sta) {
        s_netif_sta = esp_netif_create_default_wifi_sta();
    }

    esp_wifi_set_mode(WIFI_MODE_STA);
    esp_wifi_set_config(WIFI_IF_STA, &s_sta_cfg);

    s_sta_stopping    = false;
    s_sta_retry_count = 0;
    s_sta_last_error  = WIFI_STA_IDLE;
    memset(&s_sta_ip, 0, sizeof(s_sta_ip));
    xEventGroupClearBits(s_evt_group, BIT_STA_CONNECTED | BIT_STA_FAIL);

    if (s_sta_started) {
        sta_notify(WIFI_STA_CONNECTING);
        esp_wifi_connect();
    } else {
        esp_wifi_start();
    }
}

bool wifi_driver_sta_connect_block(uint32_t timeout_ms)
{
    wifi_driver_sta_connect();

    TickType_t ticks = (timeout_ms == 0) ? portMAX_DELAY : pdMS_TO_TICKS(timeout_ms);
    EventBits_t bits = xEventGroupWaitBits(s_evt_group,
                                           BIT_STA_CONNECTED | BIT_STA_FAIL,
                                           pdTRUE, pdFALSE, ticks);

    return (bits & BIT_STA_CONNECTED) != 0;
}

void wifi_driver_sta_disconnect(void)
{
    s_sta_stopping = true;
    esp_wifi_disconnect();
    esp_wifi_stop();

    s_sta_state = WIFI_STA_IDLE;
    memset(&s_sta_ip, 0, sizeof(s_sta_ip));
    xEventGroupClearBits(s_evt_group, BIT_STA_CONNECTED | BIT_STA_FAIL);
    ESP_LOGI(TAG, "STA disconnected");
}

wifi_sta_state_t wifi_driver_sta_get_state(void)
{
    return s_sta_state;
}

wifi_sta_state_t wifi_driver_sta_get_last_error(void)
{
    return s_sta_last_error;
}

/* ── 公共：AP 组 ────────────────────────────────────────── */
void wifi_driver_ap_start(const char *ssid, const char *password,
                           uint8_t channel, uint8_t max_conn,
                           wifi_ap_cb_t on_event)
{
    ensure_init();

    if (s_sta_started || s_sta_state != WIFI_STA_IDLE) {
        sta_stop_internal();
    }

    if (!s_netif_ap) {
        s_netif_ap = esp_netif_create_default_wifi_ap();
    }

    s_ap_cb = on_event;

    wifi_config_t ap_cfg = {
        .ap = {
            .channel        = channel ? channel : 1,
            .max_connection = max_conn ? max_conn : 4,
            .authmode       = WIFI_AUTH_OPEN,
        },
    };

    strncpy((char *)ap_cfg.ap.ssid, ssid, sizeof(ap_cfg.ap.ssid) - 1);
    ap_cfg.ap.ssid_len = (uint8_t)strlen(ssid);

    if (password && strlen(password) >= 8) {
        strncpy((char *)ap_cfg.ap.password, password,
                sizeof(ap_cfg.ap.password) - 1);
        ap_cfg.ap.authmode = WIFI_AUTH_WPA2_PSK;
    }

    esp_wifi_set_mode(WIFI_MODE_AP);
    esp_wifi_set_config(WIFI_IF_AP, &ap_cfg);
    esp_wifi_start();

    s_ap_active = true;
    if (s_ap_cb) {
        s_ap_cb(WIFI_AP_STARTED, 0);
    }
    ESP_LOGI(TAG, "AP started (SSID: %s)", ssid);
}

void wifi_driver_ap_stop(void)
{
    if (!s_ap_active) return;

    s_ap_active = false;
    esp_wifi_stop();

    if (s_ap_cb) {
        s_ap_cb(WIFI_AP_STOPPED, 0);
    }
    ESP_LOGI(TAG, "AP stopped");
}

bool wifi_driver_ap_is_active(void)
{
    return s_ap_active;
}
