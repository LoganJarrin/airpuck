/* BTHome v2 broadcaster on NimBLE: non-connectable advertising of the latest readings. */
#include <string.h>

#include "airpuck/bthome.h"
#include "esp_check.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "net.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"

static const char *TAG = "ble";
#define ADV_INTERVAL_UNITS 160            /* 100 ms in 0.625 ms units */

static SemaphoreHandle_t s_synced;
static uint8_t s_addr_type;
static bool s_running;

static void on_sync(void)
{
    ble_hs_util_ensure_addr(0);
    ble_hs_id_infer_auto(0, &s_addr_type);
    xSemaphoreGive(s_synced);
}

static void host_task(void *arg)
{
    nimble_port_run();                     /* returns after nimble_port_stop() */
    nimble_port_freertos_deinit();
}

esp_err_t ble_broadcast_update(const airpuck_readings_t *r)
{
    uint8_t adv[31];
    size_t length = bthome_build_adv(r, "AirPuck", adv, sizeof(adv));
    if (length == 0) {
        return ESP_ERR_INVALID_SIZE;
    }
    return ble_gap_adv_set_data(adv, (int)length) == 0 ? ESP_OK : ESP_FAIL;
}

esp_err_t ble_broadcast_extra(const airpuck_readings_t *r)
{
    if (!s_running) {
        return ESP_ERR_INVALID_STATE;
    }
    uint8_t adv[31];
    size_t length = bthome_build_adv_extra(r, "AirPuck", adv, sizeof(adv));
    if (length == 0) {
        return ESP_OK;                    /* nothing to add: keep the main packet on air */
    }
    return ble_gap_adv_set_data(adv, (int)length) == 0 ? ESP_OK : ESP_FAIL;
}

esp_err_t ble_broadcast_start(const airpuck_readings_t *r)
{
    if (s_running) {
        return ble_broadcast_update(r);
    }
    if (s_synced == NULL) {
        s_synced = xSemaphoreCreateBinary();
    }
    ESP_RETURN_ON_ERROR(nimble_port_init(), TAG, "nimble init");
    ble_hs_cfg.sync_cb = on_sync;
    nimble_port_freertos_init(host_task);
    if (xSemaphoreTake(s_synced, pdMS_TO_TICKS(3000)) != pdTRUE) {
        ESP_LOGE(TAG, "controller did not sync");
        return ESP_ERR_TIMEOUT;
    }
    s_running = true;
    ESP_RETURN_ON_ERROR(ble_broadcast_update(r), TAG, "adv data");
    const struct ble_gap_adv_params params = {
        .conn_mode = BLE_GAP_CONN_MODE_NON,
        .disc_mode = BLE_GAP_DISC_MODE_GEN,
        .itvl_min = ADV_INTERVAL_UNITS,
        .itvl_max = ADV_INTERVAL_UNITS,
    };
    int rc = ble_gap_adv_start(s_addr_type, NULL, BLE_HS_FOREVER, &params, NULL, NULL);
    return rc == 0 ? ESP_OK : ESP_FAIL;
}

void ble_broadcast_stop(void)
{
    if (!s_running) {
        return;
    }
    ble_gap_adv_stop();
    if (nimble_port_stop() == 0) {
        nimble_port_deinit();
    }
    s_running = false;
}
