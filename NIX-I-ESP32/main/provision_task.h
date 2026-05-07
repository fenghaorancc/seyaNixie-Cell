#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    PROVISION_STATE_IDLE,
    PROVISION_STATE_AP_ACTIVE,
    PROVISION_STATE_CONNECTING,
    PROVISION_STATE_DONE,
} provision_state_t;

/**
 * @brief 纯初始化：创建内部对象（EventGroup）、初始化 wifi_driver。
 *        不启动 AP，不连接 WiFi。整个生命周期只调用一次。
 */
void provision_init(void);

/**
 * @brief 启动 AP 配网：开启热点 + DNS + HTTP，等待用户连接并打开设置页面。
 *        异步，立即返回。
 */
void provision_start_ap(const char *ap_ssid);

/**
 * @brief 启动 AP 配网并阻塞等待用户提交凭证且验证连接成功。
 *
 * @param ap_ssid     AP 热点名称（如 "NIX-I-Clock-Setup"）
 * @param timeout_ms  超时(ms)，0 = 永久等待
 * @return true  用户提交凭证且 STA 连接成功，凭证已写入 NVS
 * @return false 超时
 */
bool provision_start_ap_block(const char *ap_ssid, uint32_t timeout_ms);

/**
 * @brief 关闭 AP 配网（停止 HTTP/DNS/热点）
 */
void provision_stop_ap(void);

/**
 * @brief 断开 WiFi STA 并关闭射频（省电）
 */
void provision_disconnect(void);

/**
 * @brief 使用指定 SSID/密码连接 WiFi（阻塞）
 *
 * @param ssid        WiFi 名称
 * @param password    密码（可为 NULL 表示开放网络）
 * @param timeout_ms  超时(ms)
 * @return true  连接成功
 * @return false 超时或失败
 */
bool provision_connect(const char *ssid, const char *password, uint32_t timeout_ms);

/**
 * @brief 使用 NVS 中已保存的凭证连接 WiFi（阻塞）
 *
 * @param timeout_ms 超时(ms)
 * @return true  有凭证且连接成功
 * @return false 无凭证或连接失败
 */
bool provision_try_connect_nvs(uint32_t timeout_ms);

/**
 * @brief 获取当前配网状态
 */
provision_state_t provision_get_state(void);


