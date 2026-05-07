#pragma once

#include <stdbool.h>

/**
 * @brief 初始化高压控制任务
 */
void hv_driver_init(void);

/**
 * @brief 控制 170V 高压电源的开启与关闭
 * 
 * @param enable true 为开启，false 为关闭
 */
void hv_driver_set_power(bool enable);
