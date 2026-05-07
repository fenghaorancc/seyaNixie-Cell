#include <stdio.h>
#include "display_task.h"
#include "hv_driver.h"
#include "nixie_driver.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"

static const char *TAG = "🏷 display_task 🏷";

QueueHandle_t g_display_queue = NULL;
bool g_display_ready = false;

void display_task(void *pvParameters);

/* 每个数字切换时的 PWM 淡出/淡入步数与耗时 */
#define SLOT_FADE_STEPS   5
#define SLOT_FADE_STEP_MS 6
#define SLOT_HOLD_MS      50

/**
 * @brief 淡出 → 切换数字 → 淡入，再停留一小段时间
 *
 * nixie_set_digits 参数顺序: d0=分个位, d1=分十位, d2=时个位, d3=时十位
 */
static void set_digit_with_fade(uint8_t d0, uint8_t d1, uint8_t d2, uint8_t d3)
{
    for (int i = SLOT_FADE_STEPS; i >= 0; i--) {
        nixie_set_brightness((uint8_t)(i * 100 / SLOT_FADE_STEPS));
        vTaskDelay(pdMS_TO_TICKS(SLOT_FADE_STEP_MS));
    }
    nixie_set_digits(d0, d1, d2, d3);
    for (int i = 0; i <= SLOT_FADE_STEPS; i++) {
        nixie_set_brightness((uint8_t)(i * 100 / SLOT_FADE_STEPS));
        vTaskDelay(pdMS_TO_TICKS(SLOT_FADE_STEP_MS));
    }
    vTaskDelay(pdMS_TO_TICKS(SLOT_HOLD_MS));
}

/**
 * @brief 老虎机滚动动画：四位数字均做可见的滚动效果后停在目标值
 *
 * 时十位 / 时个位 / 分个位：范围 0-9
 * 分十位：                   范围 0-5
 *
 * 未变化的位：做完整一轮循环（10 或 6 步）
 * 已变化的位：先做完整一轮循环，再额外走到目标值（range + raw 步）
 *             这样每一位至少有一次完整的视觉滚动，最终仍精确落在目标数字上
 */
static void slot_animation(
    uint8_t cur_ht, uint8_t cur_ho, uint8_t cur_mt, uint8_t cur_mo,
    uint8_t tgt_ht, uint8_t tgt_ho, uint8_t tgt_mt, uint8_t tgt_mo)
{
    uint8_t raw_ht = (uint8_t)((10 + tgt_ht - cur_ht) % 10);
    uint8_t raw_ho = (uint8_t)((10 + tgt_ho - cur_ho) % 10);
    uint8_t raw_mt = (uint8_t)(( 6 + tgt_mt - cur_mt) %  6);
    uint8_t raw_mo = (uint8_t)((10 + tgt_mo - cur_mo) % 10);

    /* 未变化 → 完整循环；已变化 → 完整循环 + 额外步数 = range + raw */
    uint8_t steps_ht = (raw_ht == 0) ? 10 : (uint8_t)(10 + raw_ht);
    uint8_t steps_ho = (raw_ho == 0) ? 10 : (uint8_t)(10 + raw_ho);
    uint8_t steps_mt = (raw_mt == 0) ?  6 : (uint8_t)( 6 + raw_mt);
    uint8_t steps_mo = (raw_mo == 0) ? 10 : (uint8_t)(10 + raw_mo);

    uint8_t max_steps = steps_ht;
    if (steps_ho > max_steps) max_steps = steps_ho;
    if (steps_mt > max_steps) max_steps = steps_mt;
    if (steps_mo > max_steps) max_steps = steps_mo;

    uint8_t d_ht = cur_ht;
    uint8_t d_ho = cur_ho;
    uint8_t d_mt = cur_mt;
    uint8_t d_mo = cur_mo;

    for (uint8_t i = 0; i < max_steps; i++) {
        if (i < steps_ht) d_ht = (d_ht + 1) % 10;
        if (i < steps_ho) d_ho = (d_ho + 1) % 10;
        if (i < steps_mt) d_mt = (d_mt + 1) %  6;
        if (i < steps_mo) d_mo = (d_mo + 1) % 10;

        set_digit_with_fade(d_mo, d_mt, d_ho, d_ht);
    }
}

void display_init()
{
    hv_driver_init();
    nixie_driver_init();
    ESP_LOGI(TAG, "Nixie driver ready.");

    g_display_queue = xQueueCreate(16, sizeof(clock_time_t));
    xTaskCreate(display_task, "display_task", 4096, NULL, 4, NULL);
    g_display_ready = true;

    nixie_set_brightness(100);
}

void display_update(clock_time_t time)
{
    if (!g_display_ready) {
        ESP_LOGW(TAG, "Display not ready, skipping update.");
        return;
    }

    hv_driver_set_power(true);
    xQueueSend(g_display_queue, &time, 0);

    ESP_LOGW(TAG, "%02d:%02d      :%02d",
        time.hour, time.minute, time.second);
}

void display_task(void *pvParameters)
{
    ESP_LOGI(TAG, "Display task started.");

    clock_time_t t;
    bool    has_prev  = false;
    uint8_t prev_hour = 0xFF;
    uint8_t prev_min  = 0xFF;
    uint8_t prev_ht   = 0;
    uint8_t prev_ho   = 0;
    uint8_t prev_mt   = 0;
    uint8_t prev_mo   = 0;

    while (1) {
        if (xQueueReceive(g_display_queue, &t, pdMS_TO_TICKS(1000)) == pdTRUE) {
            uint8_t h_tens = t.hour   / 10;
            uint8_t h_ones = t.hour   % 10;
            uint8_t m_tens = t.minute / 10;
            uint8_t m_ones = t.minute % 10;

            bool time_changed = (t.hour != prev_hour || t.minute != prev_min);

            if (!has_prev) {
                nixie_set_digits(m_ones, m_tens, h_ones, h_tens);
            } else if (time_changed) {
                slot_animation(prev_ht, prev_ho, prev_mt, prev_mo,
                               h_tens,  h_ones,  m_tens, m_ones);
            }

            if (!has_prev || time_changed) {
                prev_ht   = h_tens;
                prev_ho   = h_ones;
                prev_mt   = m_tens;
                prev_mo   = m_ones;
                prev_hour = t.hour;
                prev_min  = t.minute;
                has_prev  = true;
            }
        }

        vTaskDelay(pdMS_TO_TICKS(10));
    }
}
