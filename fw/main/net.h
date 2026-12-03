/* Wi-Fi + MQTT reporting, BLE broadcasting and BLE provisioning. */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "airpuck/command.h"
#include "airpuck/readings.h"
#include "esp_err.h"
#include "settings.h"

/* ---- Wi-Fi / MQTT ---------------------------------------------------------- */
esp_err_t net_init(void);                       /* netif + event loop + Wi-Fi driver (radio off) */
bool net_wifi_configured(void);                 /* station credentials are stored */
esp_err_t net_wifi_connect(uint32_t timeout_ms);
void net_wifi_disconnect(void);

/* Publishes one state message (and the Home Assistant discovery records when `announce`). With a
 * pre-shared key in `settings`, an mqtts:// connection uses it instead of certificates. When
 * `offer` is not NULL, also waits briefly for a retained update offer on airpuck/<id>/ota and sets
 * *offer_found if a valid one arrived. */
esp_err_t net_mqtt_report(const settings_t *settings, const airpuck_readings_t *r, bool announce,
                          ota_offer_t *offer, bool *offer_found);

/* ---- BLE --------------------------------------------------------------------- */
/* Broadcasts the readings as a BTHome v2 advertisement until ble_broadcast_stop(). */
esp_err_t ble_broadcast_start(const airpuck_readings_t *r);
esp_err_t ble_broadcast_update(const airpuck_readings_t *r);
/* Switches the advertisement to the second BTHome packet (pressure, dew point), if there is one. */
esp_err_t ble_broadcast_extra(const airpuck_readings_t *r);
void ble_broadcast_stop(void);

/* ---- provisioning ---------------------------------------------------------------- */
/* Runs Espressif's BLE provisioning service until credentials arrive or the timeout expires.
 * `service_name` and `pop` (proof of possession) are shown on the display by the caller. */
esp_err_t provisioning_run(const char *service_name, const char *pop, uint32_t timeout_s);
