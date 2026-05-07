#pragma once

#include "esp_err.h"
#include <stdint.h>
#include <stdbool.h>

/**
 * @brief 初始化辉光管驱动（SPI → 74HCT595 × 2，LEDC PWM → OE 亮度）
 */
esp_err_t nixie_driver_init(void);

/**
 * @brief 设置 4 位辉光管显示的 BCD 数字（0-9），传入 0x0F 熄灭该管
 *
 * @param d0 辉光管 0（时十位）
 * @param d1 辉光管 1（时个位）
 * @param d2 辉光管 2（分十位）
 * @param d3 辉光管 3（分个位）
 */
void nixie_set_digits(uint8_t d0, uint8_t d1, uint8_t d2, uint8_t d3);

/**
 * @brief 设置辉光管亮度
 *
 * @param percent 0 = 熄灭, 100 = 最亮
 */
void nixie_set_brightness(uint8_t percent);
