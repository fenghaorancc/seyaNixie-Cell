#include "ntp_task.h"

#include <time.h>
#include <sys/time.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "esp_log.h"
#include "esp_netif_sntp.h"

#include "wifi_driver.h"
#include "clock_task.h"

static const char *TAG = "🕒 ntp_task 🕒";

static void ntp_task(void *pvParameters);

#define BIT_SYNC_NOW  BIT0

static uint32_t            s_interval_ms = 60 * 60 * 1000;
static bool                s_synced      = false;
static EventGroupHandle_t  s_evt         = NULL;

/* NTP 服务器（阿里云主 + 腾讯云备） */
#define NTP_SERVER_PRIMARY   "ntp.tencent.com"
#define NTP_SERVER_SECONDARY "ntp.aliyun.com"


void ntp_task_init(uint32_t sync_interval_min)
{
    if (sync_interval_min > 0) {
        s_interval_ms = sync_interval_min * 60 * 1000;
    }

    s_evt = xEventGroupCreate();
    xTaskCreate(ntp_task, "ntp_task", 4096, NULL, 3, NULL);
}

void ntp_task_sync_now(void)
{
    if (s_evt) {
        xEventGroupSetBits(s_evt, BIT_SYNC_NOW);
    }
}

static bool do_sntp_sync(void)
{
    esp_sntp_config_t cfg = ESP_NETIF_SNTP_DEFAULT_CONFIG_MULTIPLE(
        2,
        ESP_SNTP_SERVER_LIST(NTP_SERVER_PRIMARY, NTP_SERVER_SECONDARY)
    );
    esp_netif_sntp_init(&cfg);

    esp_err_t ret = esp_netif_sntp_sync_wait(pdMS_TO_TICKS(30000));
    esp_netif_sntp_deinit();

    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "SNTP sync failed (%s)", esp_err_to_name(ret));
        return false;
    }

    setenv("TZ", "CST-8", 1);
    tzset();

    time_t now;
    struct tm ti;
    time(&now);
    localtime_r(&now, &ti);

    ESP_LOGI(TAG, "Synced: %04d-%02d-%02d %02d:%02d:%02d",
             ti.tm_year + 1900, ti.tm_mon + 1, ti.tm_mday,
             ti.tm_hour, ti.tm_min, ti.tm_sec);

    clock_update(ti.tm_hour, ti.tm_min, ti.tm_sec);
    return true;
}

static void ntp_task(void *pvParameters)
{
    ESP_LOGI(TAG, "NTP task started (interval %lu min)",
             (unsigned long)(s_interval_ms / 60000));

    while (1) {
        ESP_LOGI(TAG, "Connecting WiFi for NTP sync...");

        if (wifi_driver_sta_connect_block(15000)) {
            s_synced = do_sntp_sync();
        } else {
            ESP_LOGE(TAG, "WiFi connect failed, skip sync");
            s_synced = false;
        }

        wifi_driver_sta_disconnect();

        EventBits_t bits = xEventGroupWaitBits(
            s_evt, BIT_SYNC_NOW, pdTRUE, pdFALSE,
            pdMS_TO_TICKS(s_interval_ms));

        if (bits & BIT_SYNC_NOW) {
            ESP_LOGI(TAG, "Manual sync requested");
        }
    }
}