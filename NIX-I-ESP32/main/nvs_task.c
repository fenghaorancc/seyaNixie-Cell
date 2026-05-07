#include "nvs_task.h"

#include <string.h>
#include "nvs.h"
#include "nvs_flash.h"
#include "esp_log.h"

static const char *TAG = "💾 nvs_task 💾";

void nvs_task_init(void)
{
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES ||
        ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_LOGW(TAG, "NVS partition damaged, erasing...");
        nvs_flash_erase();
        ret = nvs_flash_init();
    }
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "nvs_flash_init failed (%s)", esp_err_to_name(ret));
    } else {
        ESP_LOGI(TAG, "NVS initialized");
    }
}

#define NVS_NAMESPACE   "wifi_creds"
#define NVS_KEY_SSID    "ssid"
#define NVS_KEY_PASS    "password"

bool nvs_task_get_wifi_info(char *ssid, size_t *ssid_len, char *pass, size_t *pass_len)
{
    if (!ssid || !ssid_len || !pass || !pass_len || *ssid_len == 0 || *pass_len == 0) {
        ESP_LOGE(TAG, "get_wifi_info: invalid arguments");
        return false;
    }

    nvs_handle_t h;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READONLY, &h);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "get_wifi_info: nvs_open failed (%s)", esp_err_to_name(err));
        return false;
    }

    esp_err_t e1 = nvs_get_str(h, NVS_KEY_SSID, ssid, ssid_len);
    esp_err_t e2 = nvs_get_str(h, NVS_KEY_PASS, pass, pass_len);
    nvs_close(h);

    if (e1 != ESP_OK || e2 != ESP_OK || ssid[0] == '\0') {
        ESP_LOGW(TAG, "get_wifi_info: no saved credentials (ssid=%s pass=%s)",
                 esp_err_to_name(e1), esp_err_to_name(e2));
        return false;
    }

    ESP_LOGI(TAG, "WiFi info loaded (SSID: %s)", ssid);
    return true;
}

bool nvs_task_set_wifi_info(const char *ssid, const char *pass)
{
    if (!ssid || ssid[0] == '\0') {
        ESP_LOGE(TAG, "set_wifi_info: SSID is empty");
        return false;
    }
    if (!pass) pass = "";

    nvs_handle_t h;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &h);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "set_wifi_info: nvs_open failed (%s)", esp_err_to_name(err));
        return false;
    }

    esp_err_t e1 = nvs_set_str(h, NVS_KEY_SSID, ssid);
    esp_err_t e2 = nvs_set_str(h, NVS_KEY_PASS, pass);
    esp_err_t e3 = nvs_commit(h);
    nvs_close(h);

    if (e1 != ESP_OK || e2 != ESP_OK || e3 != ESP_OK) {
        ESP_LOGE(TAG, "set_wifi_info: write failed (ssid=%s pass=%s commit=%s)",
                 esp_err_to_name(e1), esp_err_to_name(e2), esp_err_to_name(e3));
        return false;
    }

    ESP_LOGI(TAG, "WiFi info saved (SSID: %s)", ssid);
    return true;
}

bool nvs_task_clear_wifi_info(void)
{
    nvs_handle_t h;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &h);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "clear_wifi_info: nvs_open failed (%s)", esp_err_to_name(err));
        return false;
    }

    esp_err_t e1 = nvs_erase_all(h);
    esp_err_t e2 = nvs_commit(h);
    nvs_close(h);

    if (e1 != ESP_OK || e2 != ESP_OK) {
        ESP_LOGE(TAG, "clear_wifi_info: erase failed (erase=%s commit=%s)",
                 esp_err_to_name(e1), esp_err_to_name(e2));
        return false;
    }

    ESP_LOGI(TAG, "WiFi info cleared");
    return true;
}

