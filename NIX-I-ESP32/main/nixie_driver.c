#include "nixie_driver.h"
#include "driver/spi_master.h"
#include "driver/ledc.h"
#include "driver/gpio.h"
#include "esp_log.h"

static const char *TAG = "💡 nixie_driver 💡";

#define PIN_DS    GPIO_NUM_4    // SPI MOSI → 595 DS (串行数据)
#define PIN_SHCP  GPIO_NUM_5    // SPI SCLK → 595 SHCP (移位时钟)
#define PIN_STCP  GPIO_NUM_6    // SPI CS   → 595 STCP (锁存时钟)
#define PIN_OE    GPIO_NUM_7    // LEDC PWM → 595 OE#  (亮度控制)

static spi_device_handle_t s_spi;

/* ── SPI 初始化 ─────────────────────────────────────────── */

static esp_err_t init_spi(void)
{
    spi_bus_config_t bus_cfg = {
        .mosi_io_num   = PIN_DS,
        .miso_io_num   = -1,
        .sclk_io_num   = PIN_SHCP,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = 2,
    };
    ESP_ERROR_CHECK(spi_bus_initialize(SPI2_HOST, &bus_cfg, SPI_DMA_DISABLED));

    spi_device_interface_config_t dev_cfg = {
        .clock_speed_hz = 1 * 1000 * 1000,
        .mode           = 0,
        .spics_io_num   = PIN_STCP,
        .queue_size     = 1,
    };
    ESP_ERROR_CHECK(spi_bus_add_device(SPI2_HOST, &dev_cfg, &s_spi));

    return ESP_OK;
}

/* ── LEDC PWM 初始化 (OE# 亮度控制) ───────────────────── */

static esp_err_t init_pwm(void)
{
    ledc_timer_config_t timer_cfg = {
        .speed_mode      = LEDC_LOW_SPEED_MODE,
        .timer_num       = LEDC_TIMER_0,
        .duty_resolution = LEDC_TIMER_8_BIT,
        .freq_hz         = 1000,
        .clk_cfg         = LEDC_AUTO_CLK,
    };
    ESP_ERROR_CHECK(ledc_timer_config(&timer_cfg));

    ledc_channel_config_t ch_cfg = {
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .channel    = LEDC_CHANNEL_0,
        .timer_sel  = LEDC_TIMER_0,
        .gpio_num   = PIN_OE,
        .duty       = 0,
        .hpoint     = 0,
    };
    ESP_ERROR_CHECK(ledc_channel_config(&ch_cfg));

    return ESP_OK;
}

/* ── 公共接口 ──────────────────────────────────────────── */

esp_err_t nixie_driver_init(void)
{
    ESP_LOGI(TAG, "Initializing Nixie driver (DS=%d SHCP=%d STCP=%d OE=%d)",
             PIN_DS, PIN_SHCP, PIN_STCP, PIN_OE);

    ESP_ERROR_CHECK(init_spi());
    ESP_ERROR_CHECK(init_pwm());

    nixie_set_brightness(100);
    nixie_set_digits(0x0F, 0x0F, 0x0F, 0x0F);

    nixie_set_brightness(100);

    ESP_LOGI(TAG, "Nixie driver ready");
    return ESP_OK;
}

void nixie_set_digits(uint8_t d0, uint8_t d1, uint8_t d2, uint8_t d3)
{
    /*
     * 74HCT595 级联: ESP32 → U8 → U9 (Q7S 级联)
     * SPI MSB first — 先发的 8 bit 被推到 U9，后发的留在 U8
     *
     * U8 byte: [tube1 BCD (7:4)] [tube0 BCD (3:0)]
     * U9 byte: [tube3 BCD (7:4)] [tube2 BCD (3:0)]
     *
     * 发送顺序: { U9, U8 }
     */
    uint8_t u8_byte = ((d1 & 0x0F) << 4) | (d0 & 0x0F);
    uint8_t u9_byte = ((d3 & 0x0F) << 4) | (d2 & 0x0F);

    uint8_t tx[2] = { u9_byte, u8_byte };

    spi_transaction_t t = {
        .length    = 16,
        .tx_buffer = tx,
    };
    spi_device_transmit(s_spi, &t);
}


static void apply_brightness_percent(uint8_t percent)
{
    if (percent > 100) percent = 100;
    /* OE# 低有效: duty=0 -> 全亮, duty=255 -> 全灭 */
    uint32_t duty = 255 - (percent * 255 / 100);
    ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, duty);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0);
}

void nixie_set_brightness(uint8_t percent)
{
    if (percent > 100) percent = 100;
    apply_brightness_percent(percent);
}
