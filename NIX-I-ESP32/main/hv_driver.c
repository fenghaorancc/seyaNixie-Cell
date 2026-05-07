#include "hv_driver.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "driver/gpio.h"
#include "esp_log.h"

#define HV_CTRL_PIN GPIO_NUM_15

static const char *TAG = "🔌 hv_driver 🔌";

typedef enum {
    HV_CMD_OFF = 0,
    HV_CMD_ON  = 1
} hv_cmd_t;

static QueueHandle_t hv_cmd_queue = NULL;
static bool hv_power_on = false;

static void hv_driver_task(void *pvParameters)
{
    gpio_reset_pin(HV_CTRL_PIN);
    gpio_set_direction(HV_CTRL_PIN, GPIO_MODE_OUTPUT);
    gpio_set_level(HV_CTRL_PIN, 0);
    ESP_LOGI(TAG, "HV Power initialized to OFF (IO15 = 0)");

    hv_cmd_t cmd;
    while (1) {
        if (xQueueReceive(hv_cmd_queue, &cmd, portMAX_DELAY) == pdTRUE) {
            if (cmd == HV_CMD_ON) {
                if (!hv_power_on) {
                    gpio_set_level(HV_CTRL_PIN, 1);
                    ESP_LOGI(TAG, "HV Power turned ON (IO15 = 1)");
                    hv_power_on = true;
                }
            } else {
                if (hv_power_on) {
                    gpio_set_level(HV_CTRL_PIN, 0);
                    ESP_LOGI(TAG, "HV Power turned OFF (IO15 = 0)");
                    hv_power_on = false;
                }
            }
        }
    }
}

void hv_driver_init(void)
{
    if (hv_cmd_queue == NULL) {
        hv_cmd_queue = xQueueCreate(5, sizeof(hv_cmd_t));
        if (hv_cmd_queue != NULL) {
            ESP_LOGI(TAG, "HV driver task created successfully");
            xTaskCreatePinnedToCore(hv_driver_task, "hv_driver", 4096, NULL, 5, NULL, 0);
        } else {
            ESP_LOGE(TAG, "Failed to create HV command queue");
        }
    }
}

void hv_driver_set_power(bool enable)
{
    if (hv_cmd_queue != NULL) {
        hv_cmd_t cmd = enable ? HV_CMD_ON : HV_CMD_OFF;
        xQueueSend(hv_cmd_queue, &cmd, 0);
    } else {
        ESP_LOGE(TAG, "HV driver not initialized!");
    }
}
