idf_component_register(
    SRCS "app_main.c" "power.c" "sensors.c" "epd.c" "settings.c" "net_wifi.c" "ble.c" "provisioning.c" "usb_setup.c" "ota.c"
    INCLUDE_DIRS "."
    REQUIRES airpuck_core
    PRIV_REQUIRES esp_driver_gpio esp_driver_i2c esp_driver_spi esp_driver_uart esp_adc nvs_flash
                  esp_wifi esp_netif esp_event mqtt mbedtls bt wifi_provisioning
                  esp_driver_usb_serial_jtag esp-tls esp_https_ota esp_http_client app_update esp_partition
)
