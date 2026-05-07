#pragma once

#include <stdbool.h>
#include <stddef.h>

/**
 * @brief 初始化 NVS Flash（整个生命周期只需调用一次，必须在所有 NVS 操作之前）
 *        若分区损坏或版本不匹配则自动擦除重建。
 */
void nvs_task_init(void);

/**
 * @brief 从 NVS 读取已保存的 WiFi 信息
 *
 * @param ssid      输出缓冲区
 * @param ssid_len  输入：缓冲区大小；输出：实际写入长度
 * @param pass      输出缓冲区
 * @param pass_len  输入：缓冲区大小；输出：实际写入长度
 * @return true 读取成功且 SSID 非空
 * @return false 未保存或读取失败
 */
bool nvs_task_get_wifi_info(char *ssid, size_t *ssid_len, char *pass, size_t *pass_len);

/**
 * @brief 保存 WiFi 信息到 NVS
 */
bool nvs_task_set_wifi_info(const char *ssid, const char *pass);

/**
 * @brief 清除 NVS 中保存的 WiFi 信息
 */
bool nvs_task_clear_wifi_info(void);

