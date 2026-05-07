#pragma once

#include <stdbool.h>
#include <stdint.h>

/**
 * @brief 初始化 NTP 任务（需要先初始化 wifi_driver）
 *
 * 启动后台任务，周期性连接 WiFi → SNTP 同步 → 通过 clock_update() 校准时钟 → 断开 WiFi
 *
 * @param sync_interval_min  同步间隔（分钟），例如 60 表示每小时同步一次
 */
void ntp_task_init(uint32_t sync_interval_min);

/**
 * @brief 立即触发一次 NTP 同步（异步，不阻塞）
 */
void ntp_task_sync_now(void);

