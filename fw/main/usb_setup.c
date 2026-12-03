#include "usb_setup.h"

#include <stdio.h>
#include <string.h>

#include "airpuck/command.h"
#include "driver/usb_serial_jtag.h"
#include "driver/usb_serial_jtag_vfs.h"
#include "esp_check.h"
#include "esp_log.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "net.h"
#include "settings.h"

static const char *TAG = "usb_setup";
#define SETUP_LINE_MAX 400

static void reply(const char *text)
{
    usb_serial_jtag_write_bytes(text, strlen(text), pdMS_TO_TICKS(100));
    usb_serial_jtag_write_bytes("\n", 1, pdMS_TO_TICKS(100));
}

static esp_err_t apply_wifi(const command_t *c)
{
    wifi_config_t config = {0};
    memcpy(config.sta.ssid, c->a, c->a_len);
    memcpy(config.sta.password, c->b, c->b_len);
    config.sta.threshold.authmode = c->b_len ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;
    config.sta.pmf_cfg.capable = true;
    ESP_RETURN_ON_ERROR(esp_wifi_set_mode(WIFI_MODE_STA), TAG, "mode");
    return esp_wifi_set_config(WIFI_IF_STA, &config);         /* stored in NVS by the driver */
}

static void report_status(void)
{
    settings_t s;
    settings_load(&s);
    const char *mqtt = s.mqtt_uri[0] == '\0' ? "none" : (strncmp(s.mqtt_uri, "mqtts://", 8) == 0 ? "mqtts" : "mqtt");
    char line[96];
    snprintf(line, sizeof(line), "STATUS wifi=%s mqtt=%s psk=%s id=%s", net_wifi_configured() ? "yes" : "no", mqtt,
             s.psk_key_len ? "yes" : "no", settings_device_id());
    reply(line);
}

static command_result_t apply(const command_t *c, bool *done)
{
    esp_err_t err = ESP_OK;
    switch (c->kind) {
    case CMD_WIFI:
        err = apply_wifi(c);
        break;
    case CMD_MQTT:
        err = settings_save_mqtt_uri((const char *)c->a);
        break;
    case CMD_PSK:
        err = settings_save_psk((const char *)c->a, c->b, c->b_len);
        break;
    case CMD_STATUS:
        report_status();
        return CMD_OK;
    case CMD_DONE:
        *done = true;
        break;
    }
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "could not store the setting: %s", esp_err_to_name(err));
        return CMD_ERR_VALUE;
    }
    return CMD_OK;
}

esp_err_t usb_setup_run(uint32_t timeout_s)
{
    if (!usb_serial_jtag_is_driver_installed()) {
        usb_serial_jtag_driver_config_t config = USB_SERIAL_JTAG_DRIVER_CONFIG_DEFAULT();
        config.rx_buffer_size = 512;
        ESP_RETURN_ON_ERROR(usb_serial_jtag_driver_install(&config), TAG, "driver");
        usb_serial_jtag_vfs_use_driver();     /* log output goes through the driver too, so it cannot split a reply */
    }
    static char line[SETUP_LINE_MAX + 1];
    size_t used = 0;
    TickType_t deadline = xTaskGetTickCount() + pdMS_TO_TICKS(timeout_s * 1000);
    while (xTaskGetTickCount() < deadline) {
        char byte;
        if (usb_serial_jtag_read_bytes(&byte, 1, pdMS_TO_TICKS(100)) != 1) {
            continue;
        }
        if (byte != '\n') {
            if (used < SETUP_LINE_MAX) {
                line[used++] = byte;
            } else {
                used = SETUP_LINE_MAX + 1;              /* overlong: swallow until the end of the line */
            }
            continue;
        }
        if (used > SETUP_LINE_MAX) {
            reply(command_result_text(CMD_ERR_SYNTAX));
            used = 0;
            continue;
        }
        line[used] = '\0';
        used = 0;
        static command_t command;            /* holds secrets: wiped after every line */
        bool done = false;
        command_result_t result = command_parse(line, &command);
        if (result == CMD_OK) {
            result = apply(&command, &done);
        }
        bool status_sent = result == CMD_OK && command.kind == CMD_STATUS;   /* it answered with its own line */
        memset(&command, 0, sizeof(command));
        memset(line, 0, sizeof(line));
        if (!status_sent) {
            reply(command_result_text(result));
        }
        if (done) {
            usb_serial_jtag_wait_tx_done(pdMS_TO_TICKS(200));   /* let "OK" reach the host before the restart */
            return ESP_OK;
        }
        deadline = xTaskGetTickCount() + pdMS_TO_TICKS(timeout_s * 1000);   /* activity extends the window */
    }
    return ESP_ERR_TIMEOUT;
}
