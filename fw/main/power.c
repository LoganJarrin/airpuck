#include "power.h"

#include "board.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_check.h"
#include "esp_log.h"
#include "esp_sleep.h"

static const char *TAG = "power";

static adc_oneshot_unit_handle_t s_adc;
static adc_cali_handle_t s_cali;

esp_err_t power_init(void)
{
    /* The boost enable may still be held from deep sleep: release it before driving it. */
    gpio_hold_dis(PIN_PM_EN);
    const gpio_config_t out = {
        .pin_bit_mask = BIT64(PIN_PM_EN),
        .mode = GPIO_MODE_OUTPUT,
    };
    ESP_RETURN_ON_ERROR(gpio_config(&out), TAG, "PM_EN");
    gpio_set_level(PIN_PM_EN, 0);

    const gpio_config_t in = {
        .pin_bit_mask = BIT64(PIN_BUTTON) | BIT64(PIN_PGOOD_N) | BIT64(PIN_CHG_N),
        .mode = GPIO_MODE_INPUT,          /* external pull-ups on all three */
    };
    ESP_RETURN_ON_ERROR(gpio_config(&in), TAG, "inputs");

    const adc_oneshot_unit_init_cfg_t unit = {.unit_id = ADC_UNIT_1};
    ESP_RETURN_ON_ERROR(adc_oneshot_new_unit(&unit, &s_adc), TAG, "adc unit");
    const adc_oneshot_chan_cfg_t chan = {.atten = ADC_ATTEN_DB_12, .bitwidth = ADC_BITWIDTH_DEFAULT};
    ESP_RETURN_ON_ERROR(adc_oneshot_config_channel(s_adc, VBAT_ADC_CHANNEL, &chan), TAG, "adc channel");
    const adc_cali_curve_fitting_config_t cali = {
        .unit_id = ADC_UNIT_1,
        .chan = VBAT_ADC_CHANNEL,
        .atten = ADC_ATTEN_DB_12,
        .bitwidth = ADC_BITWIDTH_DEFAULT,
    };
    if (adc_cali_create_scheme_curve_fitting(&cali, &s_cali) != ESP_OK) {
        ESP_LOGW(TAG, "ADC calibration unavailable, using nominal scaling");
        s_cali = NULL;
    }
    return ESP_OK;
}

uint16_t power_battery_mv(void)
{
    int sum_mv = 0, samples = 0;
    for (int i = 0; i < 8; i++) {
        int raw = 0, mv = 0;
        if (adc_oneshot_read(s_adc, VBAT_ADC_CHANNEL, &raw) != ESP_OK) {
            continue;
        }
        if (s_cali && adc_cali_raw_to_voltage(s_cali, raw, &mv) == ESP_OK) {
            sum_mv += mv;
        } else {
            sum_mv += raw * 3300 / 4095;
        }
        samples++;
    }
    return samples ? (uint16_t)(sum_mv * VBAT_DIVIDER / samples) : 0;
}

bool power_usb_present(void)
{
    return gpio_get_level(PIN_PGOOD_N) == 0;
}

bool power_charging(void)
{
    return gpio_get_level(PIN_CHG_N) == 0;
}

bool power_button_pressed(void)
{
    return gpio_get_level(PIN_BUTTON) == 0;
}

void power_pm_rail(bool on)
{
    gpio_set_level(PIN_PM_EN, on ? 1 : 0);
}

void power_deep_sleep(uint32_t seconds, bool wake_on_usb)
{
    power_pm_rail(false);
    gpio_hold_en(PIN_PM_EN);
    uint64_t wake_mask = BIT64(PIN_BUTTON);
    if (wake_on_usb) {
        wake_mask |= BIT64(PIN_PGOOD_N);
    }
    esp_sleep_enable_ext1_wakeup_io(wake_mask, ESP_EXT1_WAKEUP_ANY_LOW);
    if (seconds) {
        esp_sleep_enable_timer_wakeup((uint64_t)seconds * 1000000ULL);
    }
    ESP_LOGI(TAG, "deep sleep for %lu s", (unsigned long)seconds);
    esp_deep_sleep_start();
}
