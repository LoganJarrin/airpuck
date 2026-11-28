/* Wi-Fi provisioning over BLE with Espressif's standard service (works with the
 * "ESP BLE Provisioning" phone apps). A custom endpoint named "mqtt" accepts the broker URI. */
#include <string.h>

#include "esp_check.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "net.h"
#include "settings.h"
#include "wifi_provisioning/manager.h"
#include "wifi_provisioning/scheme_ble.h"

static const char *TAG = "prov";
#define BIT_DONE   BIT0
#define BIT_FAILED BIT1

static EventGroupHandle_t s_events;

static void on_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    if (base != WIFI_PROV_EVENT) {
        return;
    }
    if (id == WIFI_PROV_CRED_SUCCESS) {
        xEventGroupSetBits(s_events, BIT_DONE);
    } else if (id == WIFI_PROV_CRED_FAIL) {
        ESP_LOGW(TAG, "wrong password or access point not found");
        wifi_prov_mgr_reset_sm_state_on_failure();      /* let the phone try again */
    }
}

static esp_err_t mqtt_endpoint(uint32_t session_id, const uint8_t *inbuf, ssize_t inlen,
                               uint8_t **outbuf, ssize_t *outlen, void *priv)
{
    char uri[SETTINGS_URI_MAX] = {0};
    const char *reply = "ERR";
    if (inbuf != NULL && inlen > 0 && inlen < (ssize_t)sizeof(uri)) {
        memcpy(uri, inbuf, (size_t)inlen);
        if (settings_save_mqtt_uri(uri) == ESP_OK) {
            reply = "OK";
        }
    }
    *outbuf = (uint8_t *)strdup(reply);
    if (*outbuf == NULL) {
        return ESP_ERR_NO_MEM;
    }
    *outlen = (ssize_t)strlen(reply) + 1;
    return ESP_OK;
}

esp_err_t provisioning_run(const char *service_name, const char *pop, uint32_t timeout_s)
{
    if (s_events == NULL) {
        s_events = xEventGroupCreate();
    }
    xEventGroupClearBits(s_events, BIT_DONE | BIT_FAILED);
    ESP_RETURN_ON_ERROR(esp_event_handler_register(WIFI_PROV_EVENT, ESP_EVENT_ANY_ID, on_event, NULL),
                        TAG, "handler");
    const wifi_prov_mgr_config_t config = {
        .scheme = wifi_prov_scheme_ble,
        .scheme_event_handler = WIFI_PROV_EVENT_HANDLER_NONE,   /* BLE is needed again afterwards */
    };
    ESP_RETURN_ON_ERROR(wifi_prov_mgr_init(config), TAG, "manager");
    ESP_RETURN_ON_ERROR(wifi_prov_mgr_endpoint_create("mqtt"), TAG, "endpoint");
    esp_err_t err = wifi_prov_mgr_start_provisioning(WIFI_PROV_SECURITY_1, pop, service_name, NULL);
    if (err == ESP_OK) {
        wifi_prov_mgr_endpoint_register("mqtt", mqtt_endpoint, NULL);
        EventBits_t bits = xEventGroupWaitBits(s_events, BIT_DONE, pdFALSE, pdFALSE,
                                               pdMS_TO_TICKS(timeout_s * 1000));
        err = (bits & BIT_DONE) ? ESP_OK : ESP_ERR_TIMEOUT;
        vTaskDelay(pdMS_TO_TICKS(1500));                 /* let the app read the final status */
        wifi_prov_mgr_stop_provisioning();
    }
    wifi_prov_mgr_deinit();
    esp_event_handler_unregister(WIFI_PROV_EVENT, ESP_EVENT_ANY_ID, on_event);
    esp_wifi_stop();
    return err;
}
