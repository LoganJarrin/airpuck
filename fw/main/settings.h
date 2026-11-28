/* User configuration kept in NVS. Wi-Fi credentials live in the Wi-Fi driver's own NVS area. */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "airpuck/schedule.h"
#include "esp_err.h"

#define SETTINGS_URI_MAX 128

typedef struct {
    char mqtt_uri[SETTINGS_URI_MAX];   /* e.g. mqtt://user:pass@192.168.1.10:1883 ; empty = off */
    schedule_config_t schedule;
    int16_t temp_offset_centi;         /* fine trim, subtracted after the heat-flow correction */
    uint16_t fresh_air_ppm;            /* outdoor CO2 reference for self- and forced calibration */
    float arm_k;                       /* learned thermal ratio of the sensor arm (see climate.h) */
} settings_t;

esp_err_t settings_init(void);         /* initialises NVS, erasing it if the layout changed */
void settings_load(settings_t *out);
esp_err_t settings_save_mqtt_uri(const char *uri);
esp_err_t settings_save_arm_k(float k);

/* PIN for BLE provisioning: CONFIG_AIRPUCK_PROV_POP if set, otherwise a random 8-digit PIN that
 * is created on first use and kept in NVS. */
const char *settings_provisioning_pin(void);

/* Six hex digits from the factory MAC, used in the BLE name and MQTT topics. */
const char *settings_device_id(void);
