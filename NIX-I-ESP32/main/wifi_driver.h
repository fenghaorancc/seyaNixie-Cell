#ifndef WIFI_DRIVER_H
#define WIFI_DRIVER_H

#include <stdbool.h>
#include <stdint.h>
#include "esp_netif_ip_addr.h"

/* ── 底层初始化 ───────────────────────────────────────── */

/**
 * @brief 初始化 WiFi 底层（netif / event loop / wifi stack），整个生命周期只需调用一次
 */
void wifi_driver_init(void);

/* ── STA 组 ───────────────────────────────────────────── */

typedef enum {
    WIFI_STA_IDLE,
    WIFI_STA_CONNECTING,
    WIFI_STA_CONNECTED,
    WIFI_STA_DISCONNECTED,
    WIFI_STA_WRONG_PASSWORD,
    WIFI_STA_SSID_NOT_FOUND,
    WIFI_STA_FAIL,
} wifi_sta_state_t;

typedef struct {
    wifi_sta_state_t state;
    esp_ip4_addr_t   ip;
    uint8_t          retry_count;
} wifi_sta_event_t;

typedef void (*wifi_sta_cb_t)(const wifi_sta_event_t *event);

/**
 * @brief 配置 STA 的 SSID/密码、重试次数和状态回调（不发起连接）
 */
void wifi_driver_sta_config(const char *ssid, const char *password,
                            uint8_t max_retries, wifi_sta_cb_t on_event);

/**
 * @brief 启动 STA 并发起连接（异步，结果通过 on_event 通知）
 */
void wifi_driver_sta_connect(void);

/**
 * @brief 启动 STA 并阻塞等待连接结果
 * @param timeout_ms 超时(ms)，0 = 永久等待
 * @return true 已获得 IP，false 超时或达到最大重试
 */
bool wifi_driver_sta_connect_block(uint32_t timeout_ms);

/**
 * @brief 断开 STA 并关闭射频
 */
void wifi_driver_sta_disconnect(void);

wifi_sta_state_t wifi_driver_sta_get_state(void);
wifi_sta_state_t wifi_driver_sta_get_last_error(void);

/* ── AP 组 ────────────────────────────────────────────── */

typedef enum {
    WIFI_AP_STARTED,
    WIFI_AP_STOPPED,
    WIFI_AP_STA_JOINED,
    WIFI_AP_STA_LEFT,
} wifi_ap_event_t;

typedef void (*wifi_ap_cb_t)(wifi_ap_event_t event, uint8_t aid);

/**
 * @brief 启动 AP 热点（若 STA 正在运行则先停止 STA）
 */
void wifi_driver_ap_start(const char *ssid, const char *password,
                          uint8_t channel, uint8_t max_conn,
                          wifi_ap_cb_t on_event);

/**
 * @brief 停止 AP 热点
 */
void wifi_driver_ap_stop(void);

bool wifi_driver_ap_is_active(void);

#endif /* WIFI_DRIVER_H */
