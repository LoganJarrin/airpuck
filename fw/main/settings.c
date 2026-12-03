#include "settings.h"

#include <math.h>

#include <stdio.h>
#include <string.h>

#include "esp_log.h"
#include "esp_mac.h"
#include "esp_random.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "airpuck/sensirion.h"
#include "airpuck/thermal.h"
#include "sdkconfig.h"

static const char *TAG = "settings";
#define NAMESPACE "airpuck"

esp_err_t settings_init(void)
{
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_LOGW(TAG, "erasing NVS (%s)", esp_err_to_name(err));
        err = nvs_flash_erase();
        if (err == ESP_OK) {
            err = nvs_flash_init();
        }
    }
    return err;
}

void settings_load(settings_t *out)
{
    memset(out, 0, sizeof(*out));
    out->schedule = schedule_default_config();
    schedule_set_interval(&out->schedule, CONFIG_AIRPUCK_CYCLE_SECONDS);
    out->temp_offset_centi = CONFIG_AIRPUCK_TEMP_OFFSET_CENTI;
    out->fresh_air_ppm = scd4x_fresh_air_ppm(CONFIG_AIRPUCK_FRESH_AIR_PPM);
    out->arm_k = THERMAL_K_DEFAULT;
    strlcpy(out->mqtt_uri, CONFIG_AIRPUCK_MQTT_URI, sizeof(out->mqtt_uri));

    nvs_handle_t nvs;
    if (nvs_open(NAMESPACE, NVS_READONLY, &nvs) != ESP_OK) {
        return;                         /* nothing stored yet: defaults apply */
    }
    size_t length = sizeof(out->mqtt_uri);
    if (nvs_get_str(nvs, "mqtt_uri", out->mqtt_uri, &length) != ESP_OK) {
        strlcpy(out->mqtt_uri, CONFIG_AIRPUCK_MQTT_URI, sizeof(out->mqtt_uri));
    }
    uint16_t cycle;
    if (nvs_get_u16(nvs, "cycle_s", &cycle) == ESP_OK && cycle >= 60 && cycle <= 3600) {
        schedule_set_interval(&out->schedule, cycle);
    }
    nvs_get_i16(nvs, "t_offset", &out->temp_offset_centi);
    uint16_t value;
    if (nvs_get_u16(nvs, "fresh_ppm", &value) == ESP_OK) {
        out->fresh_air_ppm = scd4x_fresh_air_ppm(value);
    }
    length = sizeof(out->psk_identity);
    size_t key_len = sizeof(out->psk_key);
    if (nvs_get_str(nvs, "psk_id", out->psk_identity, &length) == ESP_OK &&
        nvs_get_blob(nvs, "psk_key", out->psk_key, &key_len) == ESP_OK) {
        out->psk_key_len = key_len;
    } else {
        out->psk_identity[0] = '\0';
        out->psk_key_len = 0;
    }
    if (nvs_get_u16(nvs, "arm_k_milli", &value) == ESP_OK) {
        out->arm_k = thermal_sanitize_k((float)value / 1000.0f);
    }
    nvs_close(nvs);
}

esp_err_t settings_save_mqtt_uri(const char *uri)
{
    if (strlen(uri) >= SETTINGS_URI_MAX) {
        return ESP_ERR_INVALID_SIZE;
    }
    if (uri[0] != '\0' && strncmp(uri, "mqtt://", 7) != 0 && strncmp(uri, "mqtts://", 8) != 0) {
        return ESP_ERR_INVALID_ARG;
    }
    nvs_handle_t nvs;
    esp_err_t err = nvs_open(NAMESPACE, NVS_READWRITE, &nvs);
    if (err != ESP_OK) {
        return err;
    }
    err = nvs_set_str(nvs, "mqtt_uri", uri);
    if (err == ESP_OK) {
        err = nvs_commit(nvs);
    }
    nvs_close(nvs);
    return err;
}

esp_err_t settings_save_arm_k(float k)
{
    k = thermal_sanitize_k(k);
    nvs_handle_t nvs;
    esp_err_t err = nvs_open(NAMESPACE, NVS_READWRITE, &nvs);
    if (err != ESP_OK) {
        return err;
    }
    err = nvs_set_u16(nvs, "arm_k_milli", (uint16_t)lroundf(k * 1000.0f));
    if (err == ESP_OK) {
        err = nvs_commit(nvs);
    }
    nvs_close(nvs);
    return err;
}

esp_err_t settings_save_psk(const char *identity, const uint8_t *key, size_t key_len)
{
    if (key_len > SETTINGS_PSK_KEY_MAX || strlen(identity) > SETTINGS_PSK_ID_MAX) {
        return ESP_ERR_INVALID_SIZE;
    }
    nvs_handle_t nvs;
    esp_err_t err = nvs_open(NAMESPACE, NVS_READWRITE, &nvs);
    if (err != ESP_OK) {
        return err;
    }
    if (key_len == 0) {
        nvs_erase_key(nvs, "psk_id");
        nvs_erase_key(nvs, "psk_key");
    } else {
        err = nvs_set_str(nvs, "psk_id", identity);
        if (err == ESP_OK) {
            err = nvs_set_blob(nvs, "psk_key", key, key_len);
        }
    }
    if (err == ESP_OK) {
        err = nvs_commit(nvs);
    }
    nvs_close(nvs);
    return err;
}

bool settings_ota_should_try(const uint8_t sha256[32])
{
    nvs_handle_t nvs;
    if (nvs_open(NAMESPACE, NVS_READWRITE, &nvs) != ESP_OK) {
        return false;
    }
    uint8_t stored[33];
    size_t length = 32;
    bool finished = nvs_get_blob(nvs, "ota_seen", stored, &length) == ESP_OK && length == 32 &&
                    memcmp(stored, sha256, 32) == 0;
    bool go = false;
    if (!finished) {
        length = sizeof(stored);
        uint8_t tries = 0;
        if (nvs_get_blob(nvs, "ota_try", stored, &length) == ESP_OK && length == sizeof(stored) &&
            memcmp(stored, sha256, 32) == 0) {
            tries = stored[32];
        }
        go = tries < SETTINGS_OTA_TRIES;
        if (go) {
            memcpy(stored, sha256, 32);
            stored[32] = (uint8_t)(tries + 1);
            go = nvs_set_blob(nvs, "ota_try", stored, sizeof(stored)) == ESP_OK && nvs_commit(nvs) == ESP_OK;
        }
    }
    nvs_close(nvs);
    return go;
}

esp_err_t settings_save_ota_seen(const uint8_t sha256[32])
{
    nvs_handle_t nvs;
    esp_err_t err = nvs_open(NAMESPACE, NVS_READWRITE, &nvs);
    if (err != ESP_OK) {
        return err;
    }
    err = nvs_set_blob(nvs, "ota_seen", sha256, 32);
    if (err == ESP_OK) {
        err = nvs_commit(nvs);
    }
    nvs_close(nvs);
    return err;
}

const char *settings_provisioning_pin(void)
{
    static char pin[16];
    if (CONFIG_AIRPUCK_PROV_POP[0] != '\0') {
        return CONFIG_AIRPUCK_PROV_POP;
    }
    if (pin[0] != '\0') {
        return pin;
    }
    nvs_handle_t nvs;
    size_t length = sizeof(pin);
    if (nvs_open(NAMESPACE, NVS_READWRITE, &nvs) == ESP_OK) {
        if (nvs_get_str(nvs, "prov_pin", pin, &length) != ESP_OK || strlen(pin) != 8) {
            snprintf(pin, sizeof(pin), "%08lu", (unsigned long)(esp_random() % 100000000UL));
            if (nvs_set_str(nvs, "prov_pin", pin) == ESP_OK) {
                nvs_commit(nvs);
            } else {
                ESP_LOGW(TAG, "could not store the provisioning PIN; it will change on restart");
            }
        }
        nvs_close(nvs);
    } else {
        snprintf(pin, sizeof(pin), "%08lu", (unsigned long)(esp_random() % 100000000UL));
    }
    return pin;
}

const char *settings_device_id(void)
{
    static char id[7];
    if (id[0] == '\0') {
        uint8_t mac[6] = {0};
        esp_read_mac(mac, ESP_MAC_WIFI_STA);
        snprintf(id, sizeof(id), "%02X%02X%02X", mac[3], mac[4], mac[5]);
    }
    return id;
}
