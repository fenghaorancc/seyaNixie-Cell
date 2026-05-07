#include "clock_task.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/event_groups.h"
#include "display_task.h"

void clock_task(void *pvParameters);

static const char *TAG = "👀 clock_task 👀";
static clock_time_t current_time = {0, 0, 0};
bool g_clock_ready = false;
bool g_clock_first_update = false;

void clock_init()
{
    display_init();
    xTaskCreate(clock_task,   "clock",   4096, NULL, 4, NULL);
    g_clock_ready = true;
}

void clock_update(int hour, int minute, int second)
{
    if (!g_clock_ready) {
        ESP_LOGW(TAG, "Clock not ready, skipping update.");
        return;
    }
    ESP_LOGI(TAG, "Clock update: %02d:%02d:%02d", hour, minute, second);
    current_time.hour = hour;
    current_time.minute = minute;
    current_time.second = second;
    
    display_update(current_time);

    g_clock_first_update = true;
}

void clock_task(void *pvParameters)
{
    ESP_LOGI(TAG, "Clock task started.");

    while (1) {
        if (g_clock_first_update)
        {
            if (current_time.second >= 60) {
                current_time.second = 0;
                current_time.minute++;
                if (current_time.minute >= 60) {
                    current_time.minute = 0;
                    current_time.hour = (current_time.hour + 1) % 24;
                }
            }
    
            // if (current_time.second % 10 == 0 || current_time.second % 10 == 5) {

            display_update(current_time);
            // }
            
    
            current_time.second++;
        }
        
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
