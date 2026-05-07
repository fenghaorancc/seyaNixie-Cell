#include "provision_task.h"

#include <string.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "esp_log.h"
#include "esp_http_server.h"
#include "nvs_flash.h"

#include "wifi_driver.h"
#include "nvs_task.h"

static const char *TAG = "🙁 provision_task 🙁";

#define BIT_CREDENTIALS_RECEIVED  BIT0

static provision_state_t  s_state     = PROVISION_STATE_IDLE;
static EventGroupHandle_t s_evt       = NULL;
static httpd_handle_t     s_httpd     = NULL;
static int                s_dns_sock  = -1;
static TaskHandle_t       s_dns_task  = NULL;

static char s_pending_ssid[33];
static char s_pending_pass[65];
static char s_ap_ssid[33];

/* ── 配网网页 HTML ─────────────────────────────────────── */

static const char PAGE_HTML[] =
"<!DOCTYPE html><html><head>"
"<meta charset='utf-8'>"
"<meta name='viewport' content='width=device-width,initial-scale=1'>"
"<title>NIX-I Clock Setup</title>"
"<style>"
"*{box-sizing:border-box;margin:0;padding:0}"
"body{font-family:-apple-system,system-ui,sans-serif;"
"background:#1a1a2e;color:#e0e0e0;display:flex;"
"justify-content:center;align-items:center;min-height:100vh}"
".card{background:#16213e;border-radius:16px;padding:32px;"
"width:90%%;max-width:360px;box-shadow:0 8px 32px rgba(0,0,0,.4)}"
"h1{text-align:center;font-size:22px;margin-bottom:8px;color:#e94560}"
".sub{text-align:center;font-size:13px;color:#888;margin-bottom:24px}"
"label{display:block;font-size:14px;margin-bottom:6px;color:#aaa}"
"input{width:100%%;padding:12px;border:1px solid #333;border-radius:8px;"
"background:#0f3460;color:#fff;font-size:16px;margin-bottom:16px;"
"outline:none;transition:border .2s}"
"input:focus{border-color:#e94560}"
"button{width:100%%;padding:14px;border:none;border-radius:8px;"
"background:#e94560;color:#fff;font-size:16px;font-weight:600;"
"cursor:pointer;transition:background .2s}"
"button:active{background:#c73652}"
".msg{text-align:center;margin-top:16px;font-size:14px;min-height:20px}"
".err{color:#ff6b6b}.ok{color:#51cf66}"
"</style></head><body>"
"<div class='card'>"
"<h1>NIX-I Clock</h1>"
"<p class='sub'>WiFi Setup</p>"
"<form id='f'>"
"<label>WiFi Name (SSID)</label>"
"<input name='ssid' id='ssid' value='' placeholder='WiFi name' required autocomplete='off' autocapitalize='off'>"
"<label>Password</label>"
"<input name='pass' id='pass' type='password' placeholder='Password' value=''>"
"<button type='submit'>Connect</button>"
"</form>"
"<p class='msg' id='msg'></p>"
"</div>"
"<script>"
"document.getElementById('f').onsubmit=async function(e){"
"e.preventDefault();"
"var m=document.getElementById('msg');"
"m.className='msg';m.textContent='Connecting...';"
"try{"
"var r=await fetch('/save',{method:'POST',"
"headers:{'Content-Type':'application/x-www-form-urlencoded'},"
"body:'ssid='+encodeURIComponent(document.getElementById('ssid').value)"
"+'&pass='+encodeURIComponent(document.getElementById('pass').value)});"
"var j=await r.json();"
"if(j.ok){m.className='msg ok';m.textContent='Connected! ✓'}"
"else{m.className='msg err';m.textContent=j.error||'Failed'}"
"}catch(x){m.className='msg err';m.textContent='Network error'}}"
"</script></body></html>";

/* ── URL 解码 ──────────────────────────────────────────── */

static void url_decode(char *dst, const char *src, size_t dst_size)
{
    size_t di = 0;
    for (size_t i = 0; src[i] && di < dst_size - 1; i++) {
        if (src[i] == '%' && src[i+1] && src[i+2]) {
            char hex[3] = { src[i+1], src[i+2], 0 };
            dst[di++] = (char)strtol(hex, NULL, 16);
            i += 2;
        } else if (src[i] == '+') {
            dst[di++] = ' ';
        } else {
            dst[di++] = src[i];
        }
    }
    dst[di] = '\0';
}

static bool parse_form_value(const char *body, const char *key,
                              char *out, size_t out_size)
{
    char search[64];
    snprintf(search, sizeof(search), "%s=", key);
    const char *p = strstr(body, search);
    if (!p) return false;

    p += strlen(search);
    const char *end = strchr(p, '&');
    size_t len = end ? (size_t)(end - p) : strlen(p);
    if (len >= out_size) len = out_size - 1;

    char encoded[128] = {0};
    memcpy(encoded, p, len < sizeof(encoded) ? len : sizeof(encoded) - 1);
    url_decode(out, encoded, out_size);
    return true;
}

/* ── HTTP 处理函数 ─────────────────────────────────────── */

static esp_err_t handle_root(httpd_req_t *req)
{
    httpd_resp_set_type(req, "text/html");
    httpd_resp_send(req, PAGE_HTML, HTTPD_RESP_USE_STRLEN);
    return ESP_OK;
}

static esp_err_t handle_captive_redirect(httpd_req_t *req)
{
    httpd_resp_set_status(req, "302 Found");
    httpd_resp_set_hdr(req, "Location", "http://192.168.4.1/");
    httpd_resp_send(req, NULL, 0);
    return ESP_OK;
}

static esp_err_t handle_save(httpd_req_t *req)
{
    char body[256] = {0};
    int received = httpd_req_recv(req, body, sizeof(body) - 1);
    if (received <= 0) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Empty body");
        return ESP_FAIL;
    }

    char ssid[33] = {0}, pass[65] = {0};
    if (!parse_form_value(body, "ssid", ssid, sizeof(ssid)) ||
        strlen(ssid) == 0) {
        httpd_resp_set_type(req, "application/json");
        httpd_resp_sendstr(req, "{\"ok\":false,\"error\":\"SSID is required\"}");
        return ESP_OK;
    }
    parse_form_value(body, "pass", pass, sizeof(pass));

    ESP_LOGI(TAG, "Received credentials — SSID: %s", ssid);

    wifi_driver_sta_config(ssid, pass, 3, NULL);
    bool connected = wifi_driver_sta_connect_block(8000);

    if (connected) {
        httpd_resp_set_type(req, "application/json");
        httpd_resp_sendstr(req, "{\"ok\":true}");

        strncpy(s_pending_ssid, ssid, sizeof(s_pending_ssid) - 1);
        strncpy(s_pending_pass, pass, sizeof(s_pending_pass) - 1);
        xEventGroupSetBits(s_evt, BIT_CREDENTIALS_RECEIVED);
    } else {
        wifi_driver_sta_disconnect();

        const char *err_msg;
        switch (wifi_driver_sta_get_last_error()) {
        case WIFI_STA_WRONG_PASSWORD:
            err_msg = "{\"ok\":false,\"error\":\"Wrong password\"}";
            break;
        case WIFI_STA_SSID_NOT_FOUND:
            err_msg = "{\"ok\":false,\"error\":\"SSID not found\"}";
            break;
        default:
            err_msg = "{\"ok\":false,\"error\":\"Connection failed\"}";
            break;
        }
        httpd_resp_set_type(req, "application/json");
        httpd_resp_sendstr(req, err_msg);

        wifi_driver_ap_start(s_ap_ssid, NULL, 1, 4, NULL);
    }

    return ESP_OK;
}

/* ── HTTP 服务器 ───────────────────────────────────────── */

static void start_httpd(void)
{
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.max_uri_handlers = 8;
    config.lru_purge_enable = true;

    if (httpd_start(&s_httpd, &config) != ESP_OK) {
        ESP_LOGE(TAG, "Failed to start HTTP server");
        return;
    }

    /* 配置页面 */
    httpd_uri_t uri_root = {
        .uri = "/", .method = HTTP_GET, .handler = handle_root,
    };
    httpd_register_uri_handler(s_httpd, &uri_root);

    /* 表单提交 */
    httpd_uri_t uri_save = {
        .uri = "/save", .method = HTTP_POST, .handler = handle_save,
    };
    httpd_register_uri_handler(s_httpd, &uri_save);

    /* iOS / macOS captive portal 检测 */
    httpd_uri_t uri_hotspot = {
        .uri = "/hotspot-detect.html", .method = HTTP_GET,
        .handler = handle_captive_redirect,
    };
    httpd_register_uri_handler(s_httpd, &uri_hotspot);

    /* Android captive portal 检测 */
    httpd_uri_t uri_gen204 = {
        .uri = "/generate_204", .method = HTTP_GET,
        .handler = handle_captive_redirect,
    };
    httpd_register_uri_handler(s_httpd, &uri_gen204);

    /* Windows captive portal */
    httpd_uri_t uri_ncsi = {
        .uri = "/connecttest.txt", .method = HTTP_GET,
        .handler = handle_captive_redirect,
    };
    httpd_register_uri_handler(s_httpd, &uri_ncsi);

    ESP_LOGI(TAG, "HTTP server started");
}

static void stop_httpd(void)
{
    if (s_httpd) {
        httpd_stop(s_httpd);
        s_httpd = NULL;
        ESP_LOGI(TAG, "HTTP server stopped");
    }
}

/* ── DNS 劫持服务 ──────────────────────────────────────── */

static void dns_task(void *arg)
{
    struct sockaddr_in server_addr = {
        .sin_family      = AF_INET,
        .sin_port        = htons(53),
        .sin_addr.s_addr = htonl(INADDR_ANY),
    };

    s_dns_sock = socket(AF_INET, SOCK_DGRAM, 0);
    if (s_dns_sock < 0) {
        ESP_LOGE(TAG, "DNS socket create failed");
        vTaskDelete(NULL);
        return;
    }

    if (bind(s_dns_sock, (struct sockaddr *)&server_addr, sizeof(server_addr)) != 0) {
        close(s_dns_sock);
        s_dns_sock = -1;
        ESP_LOGE(TAG, "DNS bind failed");
        vTaskDelete(NULL);
        return;
    }

    /* AP 网关 IP: 192.168.4.1 */
    uint8_t ap_ip[4] = { 192, 168, 4, 1 };

    uint8_t  buf[512];
    struct sockaddr_in client;
    socklen_t client_len = sizeof(client);

    ESP_LOGI(TAG, "DNS server started");

    while (1) {
        int len = recvfrom(s_dns_sock, buf, sizeof(buf), 0,
                           (struct sockaddr *)&client, &client_len);
        if (len < 12) continue;

        /*
         * 最小化 DNS 响应：将请求原封不动作为应答，
         * 修改 flags 为标准应答，追加一条 A 记录指向 AP IP。
         */
        buf[2] = 0x81;  /* QR=1 (response), RD=1 */
        buf[3] = 0x80;  /* RA=1 */
        buf[6] = 0x00;  /* ANCOUNT = 1 */
        buf[7] = 0x01;

        /* 追加 answer: NAME(pointer) + TYPE(A) + CLASS(IN) + TTL + RDLEN + IP */
        uint8_t answer[16] = {
            0xC0, 0x0C,             /* name pointer to question */
            0x00, 0x01,             /* type A */
            0x00, 0x01,             /* class IN */
            0x00, 0x00, 0x00, 0x3C, /* TTL 60s */
            0x00, 0x04,             /* RDLENGTH 4 */
            ap_ip[0], ap_ip[1], ap_ip[2], ap_ip[3],
        };

        if (len + 16 <= (int)sizeof(buf)) {
            memcpy(buf + len, answer, 16);
            sendto(s_dns_sock, buf, len + 16, 0,
                   (struct sockaddr *)&client, client_len);
        }
    }
}

static void start_dns(void)
{
    xTaskCreate(dns_task, "dns_hijack", 4096, NULL, 3, &s_dns_task);
}

static void stop_dns(void)
{
    if (s_dns_sock >= 0) {
        close(s_dns_sock);
        s_dns_sock = -1;
    }
    if (s_dns_task) {
        vTaskDelete(s_dns_task);
        s_dns_task = NULL;
    }
    ESP_LOGI(TAG, "DNS server stopped");
}

/* ── 内部 AP 启停 ──────────────────────────────────────── */

static void enter_ap_mode(const char *ap_ssid)
{
    s_state = PROVISION_STATE_AP_ACTIVE;
    strncpy(s_ap_ssid, ap_ssid, sizeof(s_ap_ssid) - 1);
    s_ap_ssid[sizeof(s_ap_ssid) - 1] = '\0';

    wifi_driver_ap_start(ap_ssid, NULL, 1, 4, NULL);
    start_dns();
    start_httpd();

    ESP_LOGW(TAG, "============================================");
    ESP_LOGW(TAG, "  AP mode active: %s", ap_ssid);
    ESP_LOGW(TAG, "  Connect and open http://192.168.4.1");
    ESP_LOGW(TAG, "============================================");
}

static void leave_ap_mode(void)
{
    stop_httpd();
    stop_dns();
    wifi_driver_ap_stop();
    s_state = PROVISION_STATE_IDLE;
}

/* ── 公共接口 ──────────────────────────────────────────── */

void provision_init(void)
{
    if (s_evt != NULL) return;

    s_evt = xEventGroupCreate();

    wifi_driver_init();
    wifi_driver_sta_config(NULL, NULL, 3, NULL);

    ESP_LOGI(TAG, "Provision init done (AP/STA not started)");
}

void provision_start_ap(const char *ap_ssid)
{
    enter_ap_mode(ap_ssid);
}

bool provision_start_ap_block(const char *ap_ssid, uint32_t timeout_ms)
{
    xEventGroupClearBits(s_evt, BIT_CREDENTIALS_RECEIVED);
    enter_ap_mode(ap_ssid);

    TickType_t ticks = (timeout_ms == 0) ? portMAX_DELAY : pdMS_TO_TICKS(timeout_ms);
    EventBits_t bits = xEventGroupWaitBits(s_evt, BIT_CREDENTIALS_RECEIVED,
                                           pdTRUE, pdFALSE, ticks);

    if (bits & BIT_CREDENTIALS_RECEIVED) {
        (void)nvs_task_set_wifi_info(s_pending_ssid, s_pending_pass);
        vTaskDelay(pdMS_TO_TICKS(1000));
        leave_ap_mode();
        s_state = PROVISION_STATE_DONE;
        ESP_LOGI(TAG, "Provisioning complete");
        return true;
    }

    leave_ap_mode();
    return false;
}

void provision_stop_ap(void)
{
    if (s_state != PROVISION_STATE_AP_ACTIVE) return;
    leave_ap_mode();
}

void provision_disconnect(void)
{
    ESP_LOGI(TAG, "Disconnecting WiFi...");
    wifi_driver_sta_disconnect();
    if (s_state != PROVISION_STATE_AP_ACTIVE) {
        s_state = PROVISION_STATE_IDLE;
    }
}

bool provision_connect(const char *ssid, const char *password, uint32_t timeout_ms)
{
    s_state = PROVISION_STATE_CONNECTING;
    wifi_driver_sta_config(ssid, password, 3, NULL);
    bool ok = wifi_driver_sta_connect_block(timeout_ms);
    if (ok) {
        s_state = PROVISION_STATE_DONE;
    } else {
        wifi_driver_sta_disconnect();
        s_state = PROVISION_STATE_IDLE;
    }
    return ok;
}

bool provision_try_connect_nvs(uint32_t timeout_ms)
{
    char ssid[33] = {0}, pass[65] = {0};
    size_t ssid_len = sizeof(ssid);
    size_t pass_len = sizeof(pass);
    if (!nvs_task_get_wifi_info(ssid, &ssid_len, pass, &pass_len)) {
        return false;
    }
    ESP_LOGI(TAG, "Connecting with saved credentials (SSID: %s)", ssid);
    bool ret = provision_connect(ssid, pass, timeout_ms);
    return ret;
}

provision_state_t provision_get_state(void)
{
    return s_state;
}

