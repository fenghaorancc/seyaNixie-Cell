idf_component_register(SRCS "provision_task.c" "app_main.c"
                       "nixie_driver.c"
                       "display_task.c"
                       "clock_task.c"
                       "hv_driver.c"
                       "wifi_driver.c"
                       "nvs_task.c"
                       "ntp_task.c"
                       PRIV_REQUIRES spi_flash esp_psram esp_driver_spi esp_driver_ledc esp_driver_gpio nvs_flash esp_wifi esp_http_server esp_netif
                       INCLUDE_DIRS "."
                       )
