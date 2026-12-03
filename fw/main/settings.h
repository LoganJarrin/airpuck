/* User configuration kept in NVS (encrypted with a key derived from an eFuse HMAC key). Wi-Fi
 * credentials live in the Wi-Fi driver's own area of the same NVS partition. */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "airpuck/schedule.h"
#include "esp_err.h"

#define SETTINGS_URI_MAX 128
#define SETTINGS_PSK_ID_MAX 64
#define SETTINGS_PSK_KEY_MAX 64

typedef struct {
    char mqtt_uri[SETTINGS_URI_MAX];   /* e.g. mqtts://user:pass@host:8883 ; empty = off */
    schedule_config_t schedule;
    int16_t temp_offset_centi;         /* fine trim, subtracted after the heat-flow correction */
    uint16_t fresh_air_ppm;            /* outdoor CO2 reference for self- and forced calibration */
    float arm_k;                       /* learned thermal ratio of the sensor arm (see climate.h) */
    char psk_identity[SETTINGS_PSK_ID_MAX + 1];   /* TLS pre-shared key for the broker; empty = none */
    uint8_t psk_key[SETTINGS_PSK_KEY_MAX];
    size_t psk_key_len;
} settings_t;

esp_err_t settings_init(void);         /* initialises NVS, erasing it if the layout changed */
void settings_load(settings_t *out);
esp_err_t settings_save_mqtt_uri(const char *uri);
esp_err_t settings_save_arm_k(float k);

/* Stores a TLS pre-shared key for the broker; key_len 0 removes it. */
esp_err_t settings_save_psk(const char *identity, const uint8_t *key, size_t key_len);

/* Update offers. An offer is finished once installed or rejected (hash mismatch); other failures
 * (network, server) are retried up to SETTINGS_OTA_TRIES times. should_try records the attempt
 * before it starts, so a crash during an attempt also counts. */
#define SETTINGS_OTA_TRIES 3
bool settings_ota_should_try(const uint8_t sha256[32]);
esp_err_t settings_save_ota_seen(const uint8_t sha256[32]);

/* PIN for BLE provisioning: CONFIG_AIRPUCK_PROV_POP if set, otherwise a random 8-digit PIN that
 * is created on first use and kept in NVS. */
const char *settings_provisioning_pin(void);

/* Six hex digits from the factory MAC, used in the BLE name and MQTT topics. */
const char *settings_device_id(void);
