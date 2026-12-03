/* AirPuck firmware: measure, draw, broadcast, report, sleep.
 *
 * The chip deep-sleeps between cycles, on battery and on USB alike, so it adds as little heat to
 * the board as possible; everything that must survive lives in RTC memory. Temperatures are read
 * first in each cycle, before the CO2 sensor, the PM fan or the radio add any heat.
 * (CONFIG_AIRPUCK_STAY_AWAKE_ON_USB keeps it awake on USB for development.) */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "airpuck/climate.h"
#include "airpuck/readings.h"
#include "airpuck/schedule.h"
#include "airpuck/thermal.h"
#include "airpuck/ui.h"
#include "board.h"
#include "epd.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "esp_sleep.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "net.h"
#include "ota.h"
#include "power.h"
#include "sdkconfig.h"
#include "sensors.h"
#include "settings.h"
#include "usb_setup.h"

static const char *TAG = "airpuck";

#ifdef CONFIG_AIRPUCK_PROV_BLE
#define SETUP_OVER_BLE 1
#else
#define SETUP_OVER_BLE 0                   /* default: setup over the USB cable only, nothing over the air */
#endif
#ifdef CONFIG_AIRPUCK_OTA
#define OTA_ENABLED 1
#else
#define OTA_ENABLED 0
#endif

#ifdef CONFIG_AIRPUCK_STAY_AWAKE_ON_USB
#define STAY_AWAKE_ON_USB 1
#else
#define STAY_AWAKE_ON_USB 0                /* bool Kconfig options are undefined when off */
#endif

#define RTC_MAGIC            0x41505544u   /* "APUD": layout of retained_t, bump when it changes */
#define SCD41_SHOT_MS        5000
#define PM_WARMUP_MS         (CONFIG_AIRPUCK_PM_WARMUP_SECONDS * 1000)
#define PM_SAMPLES           5
#define SETUP_HOLD_MS        3000          /* hold the button this long for Wi-Fi setup ... */
#define CALIBRATE_HOLD_MS    10000         /* ... or this long for the outdoor CO2 calibration */
#define CALIBRATION_SHOTS    5             /* the datasheet asks for more than three, a minute apart */
#define SETUP_TIMEOUT_S      300
#define FAN_CLEAN_PM_RUNS    672           /* about weekly at one PM run per 15 minutes */

typedef struct {
    uint32_t magic;
    uint32_t cycle;
    uint32_t pm_runs;
    bool screen_valid;
    bool wifi_ok;
    bool announced;
    float last_pressure_pa;                /* used if one barometer reading fails */
    thermal_state_t thermal;               /* learns the sensor arm's heat-flow ratio */
    airpuck_readings_t readings;
    fb_t screen;                           /* what the panel currently shows */
} retained_t;

static RTC_DATA_ATTR retained_t s_keep;
static fb_t s_frame;
static settings_t s_settings;

static wake_reason_t wake_reason(void)
{
    switch (esp_sleep_get_wakeup_cause()) {
    case ESP_SLEEP_WAKEUP_TIMER:
        return WAKE_TIMER;
    case ESP_SLEEP_WAKEUP_EXT1:
        return (esp_sleep_get_ext1_wakeup_status() & BIT64(PIN_BUTTON)) ? WAKE_BUTTON : WAKE_USB;
    default:
        return WAKE_COLD_BOOT;
    }
}

static void show(bool full_refresh)
{
    static fb_t panel;                     /* the frame as the panel is mounted */
    fb_rotate(&s_frame, &panel, CONFIG_AIRPUCK_EPD_ROTATION);
    esp_err_t err = epd_show(&panel, s_keep.screen_valid ? &s_keep.screen : NULL, full_refresh);
    if (err == ESP_OK) {
        s_keep.screen = panel;
        s_keep.screen_valid = true;
    } else {
        s_keep.screen_valid = false;       /* next attempt starts with a full refresh */
    }
}

static void update_power_readings(airpuck_readings_t *r)
{
    r->usb_power = power_usb_present();
    r->charging = power_charging();
    r->battery_mv = power_battery_mv();
    r->battery_percent = battery_percent_from_mv(r->battery_mv);
}

static void measure_pm(airpuck_readings_t *r, uint32_t already_waited_ms)
{
    float sum1 = 0, sum25 = 0, sum10 = 0;
    int good = 0;
    if (PM_WARMUP_MS > already_waited_ms) {
        vTaskDelay(pdMS_TO_TICKS(PM_WARMUP_MS - already_waited_ms));
    }
    for (int i = 0; i < PM_SAMPLES; i++) {
        sps30_reading_t pm;
        if (sps30_read(&pm) == ESP_OK) {
            sum1 += pm.pm1_0;
            sum25 += pm.pm2_5;
            sum10 += pm.pm10;
            good++;
        }
        vTaskDelay(pdMS_TO_TICKS(1000));   /* the sensor produces one sample per second */
    }
    if (++s_keep.pm_runs % FAN_CLEAN_PM_RUNS == 0) {
        sps30_clean_fan();
    }
    r->pm_valid = good > 0;
    if (good > 0) {
        r->pm1_0 = sum1 / (float)good;
        r->pm2_5 = sum25 / (float)good;
        r->pm10 = sum10 / (float)good;
    }
}

/* Temperature, humidity and pressure, read before anything in the cycle has warmed the board.
 * Returns the pressure to give the CO2 sensor (pascal; NAN if none has ever been read). */
static float measure_climate(airpuck_readings_t *r)
{
    TickType_t reference_started = xTaskGetTickCount();
    bool reference_running = tmp117_start() == ESP_OK;

    sht4x_reading_t tip;
    r->climate_valid = sht40_measure(&tip) == ESP_OK;

    float pressure_pa = NAN, barometer_c;
    r->pressure_valid = dps368_measure(&pressure_pa, &barometer_c) == ESP_OK && dps368_plausible_pa(pressure_pa);
    if (r->pressure_valid) {
        r->pressure_hpa = pressure_pa / 100.0f;
        s_keep.last_pressure_pa = pressure_pa;
    }

    float base_c = NAN;
    if (reference_running) {
        uint32_t elapsed = pdTICKS_TO_MS(xTaskGetTickCount() - reference_started);
        if (elapsed < TMP117_CONVERSION_MS) {
            vTaskDelay(pdMS_TO_TICKS(TMP117_CONVERSION_MS - elapsed));
        }
        if (tmp117_read(&base_c) != ESP_OK) {
            base_c = NAN;
            ESP_LOGW(TAG, "reference thermometer not answering");
        }
    }

    if (thermal_update(&s_keep.thermal, r->climate_valid ? tip.temperature_c : NAN, base_c, r->usb_power)) {
        ESP_LOGI(TAG, "sensor arm ratio now %.3f (%u fits)", (double)s_keep.thermal.k, s_keep.thermal.fits);
        settings_save_arm_k(s_keep.thermal.k);
    }
    if (r->climate_valid) {
        const climate_raw_t raw = {.tip_c = tip.temperature_c, .tip_rh = tip.humidity_rh, .base_c = base_c};
        const climate_ambient_t air =
            climate_ambient(&raw, s_keep.thermal.k, (float)s_settings.temp_offset_centi / 100.0f);
        r->temperature_c = air.temperature_c;
        r->humidity_rh = air.humidity_rh;
        r->dew_point_c = air.dew_point_c;
        r->heat_correction_c = air.correction_c;
        ESP_LOGI(TAG, "tip %.2f C %.1f %%RH, root %.2f C -> %.2f C %.1f %%RH",
                 (double)tip.temperature_c, (double)tip.humidity_rh, (double)base_c,
                 (double)air.temperature_c, (double)air.humidity_rh);
    }
    return s_keep.last_pressure_pa > 0.0f ? s_keep.last_pressure_pa : NAN;
}

static void measure(const schedule_plan_t *plan, airpuck_readings_t *r)
{
    bool pm_running = false;
    float pressure_pa = measure_climate(r);
    if (scd41_set_ambient_pressure(scd4x_pressure_param(pressure_pa)) != ESP_OK) {
        ESP_LOGW(TAG, "could not pass the air pressure to the CO2 sensor");
    }
    bool shot_started = scd41_start_single_shot() == ESP_OK;
    TickType_t started = xTaskGetTickCount();
    if (plan->measure_pm) {
        pm_running = sps30_power_on() == ESP_OK && sps30_start() == ESP_OK;
        if (!pm_running) {
            ESP_LOGW(TAG, "PM sensor not answering (cable?)");
            sps30_power_off();
            r->pm_valid = false;
        }
    }
    uint32_t elapsed = pdTICKS_TO_MS(xTaskGetTickCount() - started);
    if (elapsed < SCD41_SHOT_MS + 50) {
        vTaskDelay(pdMS_TO_TICKS(SCD41_SHOT_MS + 50 - elapsed));
    }
    scd4x_reading_t co2;
    r->co2_valid = shot_started && scd41_read(&co2) == ESP_OK && co2.co2_ppm > 0;
    if (r->co2_valid) {
        r->co2_ppm = co2.co2_ppm;
    }
    if (pm_running) {
        measure_pm(r, pdTICKS_TO_MS(xTaskGetTickCount() - started));
        sps30_power_off();
    }
}

static void usb_setup_task(void *arg)
{
    if (usb_setup_run(SETUP_TIMEOUT_S) == ESP_OK) {
        esp_restart();                     /* DONE from the host tool: come back up with the new settings */
    }
    vTaskDelete(NULL);
}

static void run_setup_mode(void)
{
    esp_err_t err;
    if (SETUP_OVER_BLE) {
        char name[20], line[32];
        const char *pop = settings_provisioning_pin();
        snprintf(name, sizeof(name), "BLE: AirPuck-%s", settings_device_id());
        snprintf(line, sizeof(line), "PIN %s", pop);
        ui_render_message(&s_frame, "WI-FI SETUP", "USB: provision.py", name, line);
        show(true);
        xTaskCreate(usb_setup_task, "usb_setup", 4096, NULL, 5, NULL);   /* the cable works too */
        err = provisioning_run(name + 5, pop, SETUP_TIMEOUT_S);
    } else {
        ui_render_message(&s_frame, "WI-FI SETUP", "Connect USB and run", "tools/provision.py", NULL);
        show(true);
        err = usb_setup_run(SETUP_TIMEOUT_S);
    }
    ESP_LOGI(TAG, "setup: %s", esp_err_to_name(err));
    s_keep.announced = false;
    s_keep.screen_valid = false;
    esp_restart();                         /* come back up cleanly with the new settings */
}

/* Outdoor (or open-window) CO2 calibration: a few single shots a minute apart in fresh air, then a
 * forced recalibration to the configured outdoor level. */
static void run_co2_calibration(void)
{
    char line[32];
    snprintf(line, sizeof(line), "Reference %u ppm", s_settings.fresh_air_ppm);
    ui_render_message(&s_frame, "CO2 CALIBRATION", "Outdoors or by a window", "Takes 5 minutes", line);
    show(true);
    update_power_readings(&s_keep.readings);   /* fresh USB and charging flags for the estimator */
    float pressure_pa = measure_climate(&s_keep.readings);
    scd41_set_ambient_pressure(scd4x_pressure_param(pressure_pa));
    uint16_t last_ppm = 0;
    for (int shot = 0; shot < CALIBRATION_SHOTS; shot++) {
        scd41_start_single_shot();
        vTaskDelay(pdMS_TO_TICKS(60000));
        scd4x_reading_t co2;
        if (scd41_read(&co2) == ESP_OK) {
            last_ppm = co2.co2_ppm;
            ESP_LOGI(TAG, "calibration shot %d: %u ppm", shot + 1, co2.co2_ppm);
        }
    }
    int16_t correction = 0;
    esp_err_t err = ESP_ERR_INVALID_STATE;
    if (!scd4x_frc_plausible(last_ppm, s_settings.fresh_air_ppm)) {
        /* far too much CO2 for outdoor air: calibrating here would make every later reading wrong */
        snprintf(line, sizeof(line), "Read %u ppm", last_ppm);
        ui_render_message(&s_frame, "NOT OUTDOOR AIR", line, "Go outdoors or open a", "window wide, retry");
    } else if ((err = scd41_forced_recalibration(s_settings.fresh_air_ppm, &correction)) == ESP_OK) {
        snprintf(line, sizeof(line), "Corrected by %d ppm", correction);
        ui_render_message(&s_frame, "CO2 CALIBRATED", line, NULL, NULL);
    } else {
        ui_render_message(&s_frame, "CALIBRATION FAILED", "Hold the button 10 s", "to try again", NULL);
    }
    ESP_LOGI(TAG, "forced recalibration: %s, %d ppm", esp_err_to_name(err), correction);
    show(true);
    vTaskDelay(pdMS_TO_TICKS(5000));
    s_keep.screen_valid = false;           /* the next cycle redraws everything */
}

/* Downloads and installs an offered update; restarts into it on success. An offer is finished once
 * installed or rejected for a hash mismatch; network failures are retried on later cycles, at most
 * SETTINGS_OTA_TRIES times. */
static void install_update(const ota_offer_t *offer)
{
    if (ota_running_image_pending() || !settings_ota_should_try(offer->sha256)) {
        return;
    }
    ui_render_message(&s_frame, "UPDATING", "Do not unplug USB", NULL, NULL);
    show(true);
    esp_err_t err = ota_apply(offer);
    if (err == ESP_OK || err == ESP_ERR_INVALID_CRC) {
        settings_save_ota_seen(offer->sha256);
    }
    if (err == ESP_OK) {
        s_keep.screen_valid = false;
        esp_restart();
    }
    ESP_LOGW(TAG, "update not installed: %s", esp_err_to_name(err));
    s_keep.screen_valid = false;           /* redraw the readings over the message */
}

static void low_battery_shutdown(void)
{
    ui_render_message(&s_frame, "BATTERY EMPTY", "Connect USB-C to charge", NULL, NULL);
    show(true);
    epd_hold_pins();
    power_deep_sleep(0, true);
}

static uint32_t run_cycle(wake_reason_t reason)
{
    airpuck_readings_t *r = &s_keep.readings;
    update_power_readings(r);
    schedule_plan_t plan = schedule_plan(&s_settings.schedule, s_keep.cycle, reason, r->usb_power,
                                         r->battery_mv, net_wifi_configured());
    if (plan.shutdown) {
        low_battery_shutdown();
    }
    measure(&plan, r);
    update_power_readings(r);              /* the PM run loads the battery: read it again */
    ESP_LOGI(TAG, "cycle %lu: CO2 %u ppm, %.2f C, %.1f %%RH, %.1f hPa, PM2.5 %.1f, battery %u mV%s",
             (unsigned long)s_keep.cycle, r->co2_ppm, (double)r->temperature_c, (double)r->humidity_rh,
             (double)r->pressure_hpa, (double)r->pm2_5, r->battery_mv, r->usb_power ? " (USB)" : "");

    ble_broadcast_start(r);                /* main packet while the panel refreshes ... */
    const ui_status_t status = {.wifi_ok = s_keep.wifi_ok, .ble_on = true};
    ui_render_main(&s_frame, r, &status);
    show(plan.full_refresh || !s_keep.screen_valid);
    ble_broadcast_extra(r);                /* ... then pressure and dew point */
    vTaskDelay(pdMS_TO_TICKS(CONFIG_AIRPUCK_BLE_WINDOW_MS));
    ble_broadcast_stop();

    if (plan.report_wifi) {
        static ota_offer_t offer;
        bool offer_found = false;
        /* updates only on USB power, and only over an encrypted, authenticated broker connection:
         * whoever can publish to the offer topic can install firmware */
        bool listen = OTA_ENABLED && r->usb_power && strncmp(s_settings.mqtt_uri, "mqtts://", 8) == 0;
        s_keep.wifi_ok = net_wifi_connect(10000) == ESP_OK &&
                         net_mqtt_report(&s_settings, r, !s_keep.announced, listen ? &offer : NULL,
                                         listen ? &offer_found : NULL) == ESP_OK;
        s_keep.announced = s_keep.announced || s_keep.wifi_ok;
        if (offer_found) {
            install_update(&offer);
        }
        net_wifi_disconnect();
    }
    s_keep.cycle++;
    return plan.sleep_seconds;
}

/* Waits up to `seconds` while on USB; returns early on a button press or when USB goes away. */
static wake_reason_t wait_awake(uint32_t seconds)
{
    for (uint32_t waited_ms = 0; waited_ms < seconds * 1000; waited_ms += 50) {
        if (power_button_pressed()) {
            return WAKE_BUTTON;
        }
        if (!power_usb_present()) {
            break;
        }
        vTaskDelay(pdMS_TO_TICKS(50));
    }
    return WAKE_TIMER;
}

void app_main(void)
{
    wake_reason_t reason = wake_reason();
    bool fresh = s_keep.magic != RTC_MAGIC;
    if (fresh) {
        memset(&s_keep, 0, sizeof(s_keep));
        s_keep.magic = RTC_MAGIC;
        reason = WAKE_COLD_BOOT;
    }
    ESP_ERROR_CHECK(settings_init());
    settings_load(&s_settings);
    if (fresh) {
        thermal_init(&s_keep.thermal);
        s_keep.thermal.k = s_settings.arm_k;   /* what earlier charges taught it */
    }
    ESP_ERROR_CHECK(power_init());
    ESP_ERROR_CHECK(epd_init());
    ESP_ERROR_CHECK(sensors_i2c_init());
    ESP_ERROR_CHECK(net_init());
    if (reason == WAKE_COLD_BOOT) {
        vTaskDelay(pdMS_TO_TICKS(1000));   /* SCD41 needs 1 s after power-up */
        if (scd41_configure(s_settings.schedule.cycle_seconds, s_settings.fresh_air_ppm) != ESP_OK) {
            ESP_LOGE(TAG, "SCD41 not responding");
        }
    }

    for (;;) {
        if (reason == WAKE_BUTTON) {       /* tap: refresh now; 3 s: Wi-Fi setup; 10 s: CO2 calibration */
            uint32_t held_ms = 0;
            while (power_button_pressed() && held_ms < CALIBRATE_HOLD_MS) {
                vTaskDelay(pdMS_TO_TICKS(50));
                held_ms += 50;
            }
            if (held_ms >= CALIBRATE_HOLD_MS) {
                run_co2_calibration();
            } else if (held_ms >= SETUP_HOLD_MS) {
                run_setup_mode();
            }
        }
        uint32_t sleep_seconds = run_cycle(reason);
        ota_confirm_running_image();       /* a completed cycle keeps a freshly installed update */
        bool usb = power_usb_present();
        if (!usb || !STAY_AWAKE_ON_USB) {
            epd_hold_pins();
            /* PGOOD is low the whole time USB is present, so it can only be a wake source on battery */
            power_deep_sleep(sleep_seconds, !usb);
        }
        reason = wait_awake(sleep_seconds);
    }
}
