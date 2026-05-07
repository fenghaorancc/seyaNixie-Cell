/*
 * SPDX-FileCopyrightText: 2010-2022 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: CC0-1.0
 */

#include <stdio.h>
#include <inttypes.h>
#include <time.h>
#include <sys/time.h>
#include "esp_netif_sntp.h"
#include "sdkconfig.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_chip_info.h"
#include "esp_flash.h"
#include "esp_system.h"
#include "nvs_flash.h"
#include "display_task.h"
#include "nixie_driver.h"
#include "hv_driver.h"
#include "wifi_driver.h"
#include "provision_task.h"
#include "ntp_task.h"
#include "clock_task.h"
#include "nvs_task.h"

static const char *TAG = "NIX-I Clock 🏠";


void app_main(void)
{
    ESP_LOGW(TAG, "=== NIX-I Clock Starting ===");
    // nvs_task_init();
    // nvs_task_set_wifi_info("YOUR_SSID", "YOUR_PASSWORD");
    // return;
    /* ======================================== */
    /*               清除 NVS 凭证          */
    /* ======================================== */
    // {
    //     ESP_LOGW(TAG, "!!! Clearing credentials from NVS !!!");
    //     nvs_flash_erase();
    //     nvs_flash_init();
    //     ESP_LOGW(TAG, "NVS cleared. 10s Restarting...");
    //     vTaskDelay(pdMS_TO_TICKS(10000));
    //     esp_restart();
    // }
    /* ======================================== */

    /* ======================================== */
    /*            WiFi 连接测试代码               */
    /* ======================================== */
    // {
    //     wifi_drv_config_t wifi_cfg = {
    //         .ssid            = "YOUR_SSID",
    //         .password        = "YOUR_PASSWORD",
    //         .max_retries     = 5,
    //         .on_state_change = NULL,
    //     };
    //     wifi_driver_init(&wifi_cfg);
    //     int round = 0;
    //     while (1) {
    //         ESP_LOGW(TAG, "=== WiFi test round %d ===", ++round);
    //         if (wifi_driver_connect_block(15000)) {
    //             ESP_LOGI(TAG, "WiFi connected! Syncing time via SNTP...");
    //             // esp_sntp_config_t sntp_cfg = ESP_NETIF_SNTP_DEFAULT_CONFIG("ntp.aliyun.com");
    //             esp_sntp_config_t sntp_cfg = ESP_NETIF_SNTP_DEFAULT_CONFIG("ntp.tencent.com");
    //             esp_netif_sntp_init(&sntp_cfg);
    //             if (esp_netif_sntp_sync_wait(pdMS_TO_TICKS(10000)) == ESP_OK) {
    //                 setenv("TZ", "CST-8", 1);
    //                 tzset();
    //                 time_t now;
    //                 struct tm timeinfo;
    //                 time(&now);
    //                 localtime_r(&now, &timeinfo);
    //                 ESP_LOGI(TAG, "成都时间: %04d-%02d-%02d %02d:%02d:%02d",
    //                          timeinfo.tm_year + 1900, timeinfo.tm_mon + 1,
    //                          timeinfo.tm_mday, timeinfo.tm_hour,
    //                          timeinfo.tm_min, timeinfo.tm_sec);
    //             } else {
    //                 ESP_LOGE(TAG, "SNTP sync timeout");
    //             }
    //             esp_netif_sntp_deinit();
    //         } else {
    //             ESP_LOGE(TAG, "WiFi connect failed");
    //         }
    //         wifi_driver_disconnect();
    //         ESP_LOGI(TAG, "WiFi off, sleeping 30s ...");
    //         vTaskDelay(pdMS_TO_TICKS(30000));
    //     }
    // }
    /* ======================================== */

    /* ======================================== */
    /*               高压模块测试代码             */
    /* ======================================== */
    // {
    //     hv_driver_init();
    //     ESP_LOGW(TAG, "=== HV Task Test Started ===");
    //     vTaskDelay(pdMS_TO_TICKS(500));
    //     bool test_hv_state = false;
    //     int tick = 0;
    //     while (1) {
    //         test_hv_state = !test_hv_state;
    //         ESP_LOGI(TAG, "Sending HV command: %s", test_hv_state ? "ON" : "OFF");
    //         hv_driver_set_power(test_hv_state);
    //         ESP_LOGI(TAG, "Tick %d — command sent", tick++);
    //         vTaskDelay(pdMS_TO_TICKS(3000));
    //     }
    // }
    /* ======================================== */

    /* ======================================== */
    /*          辉光管逐管 (0-9 循环) 测试代码      */
    /* ======================================== */
    // {
    //     nixie_driver_init();
    //     hv_driver_init();
    //     hv_driver_set_power(true);
    //     static uint8_t test_digit = 0;
    //     static uint8_t test_digit_sleep = 0;
    //     while (1) {
    //         ESP_LOGE(TAG, "TEST: digit=%d  pos=d0  A=%d B=%d C=%d D=%d",
    //                     test_digit,
    //                     (test_digit >> 0) & 1,
    //                     (test_digit >> 1) & 1,
    //                     (test_digit >> 2) & 1,
    //                     (test_digit >> 3) & 1);
    //         nixie_set_digits(0, test_digit, 0, 0);
    //         vTaskDelay(pdMS_TO_TICKS(200 + test_digit_sleep));
    //         test_digit = (test_digit + 1) % 11;
    //         test_digit_sleep =  (test_digit_sleep + 10) % 800;
    //     }
    // }
    /* ======================================== */


    nvs_task_init();
    provision_init();

    if (!provision_try_connect_nvs(10000)) {
        /* 无凭证或连接失败：清凭证、开 AP 配网，配网成功后重启 */
        nvs_task_clear_wifi_info();
        if (provision_start_ap_block("NIX-I-Clock-Setup", 0)) {
            /* 用户提交且连接成功，凭证已保存，重启后走「有凭证」流程 */
            esp_restart();
        }
        /* 超时未配网成功则重启再试 */
        esp_restart();
    }

    
    /* 有凭证且连接成功：断开 WiFi 省电，然后正常初始化并运行 */
    provision_disconnect();
    
    ntp_task_init(24 * 60); // 24小时同步一次
    clock_init();
    // ntp_task_sync_now();

    while (1) {
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
