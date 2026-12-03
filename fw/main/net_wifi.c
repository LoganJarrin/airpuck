#include <stdatomic.h>
#include <stdio.h>
#include <string.h>

#include "esp_check.h"
#include "esp_crt_bundle.h"
#include "esp_tls.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "mqtt_client.h"
#include "net.h"
#include "settings.h"

static const char *TAG = "net";

#define BIT_GOT_IP       BIT0
#define BIT_WIFI_FAILED  BIT1
#define BIT_MQTT_UP      BIT2
#define BIT_MQTT_FAILED  BIT3
#define BIT_OTA_OFFER    BIT4

#define WIFI_RETRIES     2

static EventGroupHandle_t s_events;
static bool s_wifi_started;
static bool s_connecting;
static int s_retries;
static atomic_int s_unacked;
static ota_offer_t *s_offer;                  /* where an update offer is stored while listening */
static char s_offer_text[OTA_URL_MAX + 80];
#define OTA_LISTEN_MS 1500            /* raised by this task, lowered by the MQTT task */

static void on_wifi_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    if (!s_connecting) {
        return;                            /* provisioning drives the station by itself */
    }
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        if (s_retries++ < WIFI_RETRIES) {
            esp_wifi_connect();
        } else {
            xEventGroupSetBits(s_events, BIT_WIFI_FAILED);
        }
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        xEventGroupSetBits(s_events, BIT_GOT_IP);
    }
}

esp_err_t net_init(void)
{
    s_events = xEventGroupCreate();
    ESP_RETURN_ON_ERROR(esp_netif_init(), TAG, "netif");
    ESP_RETURN_ON_ERROR(esp_event_loop_create_default(), TAG, "event loop");
    esp_netif_create_default_wifi_sta();
    const wifi_init_config_t config = WIFI_INIT_CONFIG_DEFAULT();
    ESP_RETURN_ON_ERROR(esp_wifi_init(&config), TAG, "wifi init");
    ESP_RETURN_ON_ERROR(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_wifi_event, NULL),
                        TAG, "wifi handler");
    ESP_RETURN_ON_ERROR(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_wifi_event, NULL),
                        TAG, "ip handler");
    return esp_wifi_set_mode(WIFI_MODE_STA);
}

bool net_wifi_configured(void)
{
    wifi_config_t config = {0};
    return esp_wifi_get_config(WIFI_IF_STA, &config) == ESP_OK && config.sta.ssid[0] != 0;
}

esp_err_t net_wifi_connect(uint32_t timeout_ms)
{
    xEventGroupClearBits(s_events, BIT_GOT_IP | BIT_WIFI_FAILED);
    s_retries = 0;
    s_connecting = true;
    ESP_RETURN_ON_ERROR(esp_wifi_start(), TAG, "wifi start");
    s_wifi_started = true;
    EventBits_t bits = xEventGroupWaitBits(s_events, BIT_GOT_IP | BIT_WIFI_FAILED, pdFALSE, pdFALSE,
                                           pdMS_TO_TICKS(timeout_ms));
    if (bits & BIT_GOT_IP) {
        return ESP_OK;
    }
    ESP_LOGW(TAG, "Wi-Fi: %s", (bits & BIT_WIFI_FAILED) ? "association failed" : "timed out");
    return ESP_ERR_TIMEOUT;
}

void net_wifi_disconnect(void)
{
    s_connecting = false;
    if (s_wifi_started) {
        esp_wifi_disconnect();
        esp_wifi_stop();
        s_wifi_started = false;
    }
}

/* ---- MQTT ---------------------------------------------------------------------- */
static void on_mqtt_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    switch ((esp_mqtt_event_id_t)id) {
    case MQTT_EVENT_CONNECTED:
        xEventGroupSetBits(s_events, BIT_MQTT_UP);
        break;
    case MQTT_EVENT_PUBLISHED:
        atomic_fetch_sub(&s_unacked, 1);
        break;
    case MQTT_EVENT_DATA: {
        esp_mqtt_event_handle_t event = data;
        if (s_offer != NULL && event->current_data_offset == 0 && event->data_len == event->total_data_len &&
            event->data_len < (int)sizeof(s_offer_text)) {
            memcpy(s_offer_text, event->data, event->data_len);
            s_offer_text[event->data_len] = '\0';
            if (ota_offer_parse(s_offer_text, s_offer)) {
                xEventGroupSetBits(s_events, BIT_OTA_OFFER);
            }
        }
        break;
    }
    case MQTT_EVENT_ERROR:
    case MQTT_EVENT_DISCONNECTED:
        xEventGroupSetBits(s_events, BIT_MQTT_FAILED);
        break;
    default:
        break;
    }
}

static void publish(esp_mqtt_client_handle_t client, const char *topic, const char *payload, bool retain)
{
    if (esp_mqtt_client_publish(client, topic, payload, 0, 1, retain) >= 0) {
        atomic_fetch_add(&s_unacked, 1);
    }
}

static void announce_sensor(esp_mqtt_client_handle_t client, const char *id, const char *key,
                            const char *name, const char *device_class, const char *unit)
{
    char topic[96], payload[512];
    snprintf(topic, sizeof(topic), "homeassistant/sensor/airpuck_%s/%s/config", id, key);
    snprintf(payload, sizeof(payload),
             "{\"name\":\"%s\",\"unique_id\":\"airpuck_%s_%s\",\"state_topic\":\"airpuck/%s/state\","
             "\"value_template\":\"{{ value_json.%s }}\",\"device_class\":\"%s\","
             "\"unit_of_measurement\":\"%s\",\"state_class\":\"measurement\","
             "\"expire_after\":3600,"
             "\"device\":{\"identifiers\":[\"airpuck_%s\"],\"name\":\"AirPuck %s\","
             "\"model\":\"AirPuck rev B\",\"manufacturer\":\"AirPuck\"}}",
             name, id, key, id, key, device_class, unit, id, id);
    publish(client, topic, payload, true);
}

esp_err_t net_mqtt_report(const settings_t *settings, const airpuck_readings_t *r, bool announce,
                          ota_offer_t *offer, bool *offer_found)
{
    const char *uri = settings->mqtt_uri;
    if (offer_found) {
        *offer_found = false;
    }
    if (uri[0] == '\0') {
        return ESP_ERR_NOT_FOUND;
    }
    const char *id = settings_device_id();
    /* A pre-shared key (symmetric only, so nothing for a future quantum computer to break) replaces
     * certificate checking; without one, the broker's certificate is checked against public CAs. */
    static psk_hint_key_t psk;
    bool use_psk = settings->psk_key_len > 0 && strncmp(uri, "mqtts://", 8) == 0;
    psk = (psk_hint_key_t){.key = settings->psk_key, .key_size = settings->psk_key_len, .hint = settings->psk_identity};
    const esp_mqtt_client_config_t config = {
        .broker.address.uri = uri,
        .broker.verification.crt_bundle_attach = use_psk ? NULL : esp_crt_bundle_attach,
        .broker.verification.psk_hint_key = use_psk ? &psk : NULL,
        .network.timeout_ms = 4000,
    };
    esp_mqtt_client_handle_t client = esp_mqtt_client_init(&config);
    if (client == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    atomic_store(&s_unacked, 0);
    xEventGroupClearBits(s_events, BIT_MQTT_UP | BIT_MQTT_FAILED);
    esp_mqtt_client_register_event(client, MQTT_EVENT_ANY, on_mqtt_event, NULL);
    esp_err_t err = esp_mqtt_client_start(client);
    if (err == ESP_OK) {
        EventBits_t bits = xEventGroupWaitBits(s_events, BIT_MQTT_UP | BIT_MQTT_FAILED, pdFALSE, pdFALSE,
                                               pdMS_TO_TICKS(6000));
        err = (bits & BIT_MQTT_UP) ? ESP_OK : ESP_ERR_TIMEOUT;
    }
    if (err == ESP_OK) {
        if (announce) {
            announce_sensor(client, id, "co2", "CO2", "carbon_dioxide", "ppm");
            announce_sensor(client, id, "temperature", "Temperature", "temperature", "°C");
            announce_sensor(client, id, "humidity", "Humidity", "humidity", "%");
            announce_sensor(client, id, "dew_point", "Dew point", "temperature", "°C");
            announce_sensor(client, id, "pressure", "Pressure", "atmospheric_pressure", "hPa");
            announce_sensor(client, id, "pm25", "PM2.5", "pm25", "µg/m³");
            announce_sensor(client, id, "pm10", "PM10", "pm10", "µg/m³");
            announce_sensor(client, id, "battery", "Battery", "battery", "%");
        }
        char topic[48], payload[448];
        int n = snprintf(payload, sizeof(payload), "{\"battery\":%u,\"battery_mv\":%u,\"usb\":%s,\"charging\":%s",
                         r->battery_percent, r->battery_mv, r->usb_power ? "true" : "false",
                         r->charging ? "true" : "false");
        if (r->co2_valid) {
            n += snprintf(payload + n, sizeof(payload) - n, ",\"co2\":%u", r->co2_ppm);
        }
        if (r->climate_valid) {
            n += snprintf(payload + n, sizeof(payload) - n,
                          ",\"temperature\":%.2f,\"humidity\":%.1f,\"dew_point\":%.2f,\"heat_correction\":%.2f",
                          (double)r->temperature_c, (double)r->humidity_rh, (double)r->dew_point_c,
                          (double)r->heat_correction_c);
        }
        if (r->pressure_valid) {
            n += snprintf(payload + n, sizeof(payload) - n, ",\"pressure\":%.2f", (double)r->pressure_hpa);
        }
        if (r->pm_valid) {
            n += snprintf(payload + n, sizeof(payload) - n, ",\"pm1\":%.1f,\"pm25\":%.1f,\"pm10\":%.1f",
                          (double)r->pm1_0, (double)r->pm2_5, (double)r->pm10);
        }
        snprintf(payload + n, sizeof(payload) - n, "}");
        snprintf(topic, sizeof(topic), "airpuck/%s/state", id);
        publish(client, topic, payload, false);
        for (int waited = 0; atomic_load(&s_unacked) > 0 && waited < 3000; waited += 50) {
            vTaskDelay(pdMS_TO_TICKS(50));     /* QoS 1: wait for the broker's acknowledgements */
        }
        err = atomic_load(&s_unacked) > 0 ? ESP_ERR_TIMEOUT : ESP_OK;
    }
    if (err == ESP_OK && offer != NULL && offer_found != NULL) {
        /* an update is offered as a retained message, so it arrives as soon as we subscribe */
        char ota_topic[48];
        snprintf(ota_topic, sizeof(ota_topic), "airpuck/%s/ota", id);
        xEventGroupClearBits(s_events, BIT_OTA_OFFER);
        s_offer = offer;
        if (esp_mqtt_client_subscribe(client, ota_topic, 1) >= 0) {
            EventBits_t bits = xEventGroupWaitBits(s_events, BIT_OTA_OFFER, pdTRUE, pdFALSE, pdMS_TO_TICKS(OTA_LISTEN_MS));
            *offer_found = (bits & BIT_OTA_OFFER) != 0;
        }
        s_offer = NULL;
    }
    esp_mqtt_client_stop(client);
    esp_mqtt_client_destroy(client);
    return err;
}
