#include "sensors.h"

#include <string.h>

#include "board.h"
#include "delay.h"
#include "driver/i2c_master.h"
#include "driver/uart.h"
#include "esp_check.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "power.h"

static const char *TAG = "sensors";
#define I2C_TIMEOUT_MS 100

static i2c_master_bus_handle_t s_bus;
static i2c_master_dev_handle_t s_scd41;
static i2c_master_dev_handle_t s_sht40;
static i2c_master_dev_handle_t s_dps368;
static i2c_master_dev_handle_t s_tmp117;

/* ---- I2C ------------------------------------------------------------------- */
esp_err_t sensors_i2c_init(void)
{
    const i2c_master_bus_config_t bus = {
        .i2c_port = I2C_NUM_0,
        .sda_io_num = PIN_I2C_SDA,
        .scl_io_num = PIN_I2C_SCL,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,           /* external 4.7k pull-ups on the board */
    };
    ESP_RETURN_ON_ERROR(i2c_new_master_bus(&bus, &s_bus), TAG, "bus");
    i2c_device_config_t dev = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = SCD4X_I2C_ADDR,
        .scl_speed_hz = I2C_FREQ_HZ,
    };
    ESP_RETURN_ON_ERROR(i2c_master_bus_add_device(s_bus, &dev, &s_scd41), TAG, "scd41");
    dev.device_address = SHT4X_I2C_ADDR;
    ESP_RETURN_ON_ERROR(i2c_master_bus_add_device(s_bus, &dev, &s_sht40), TAG, "sht45");
    dev.device_address = DPS368_I2C_ADDR;
    ESP_RETURN_ON_ERROR(i2c_master_bus_add_device(s_bus, &dev, &s_dps368), TAG, "dps368");
    dev.device_address = TMP117_I2C_ADDR;
    return i2c_master_bus_add_device(s_bus, &dev, &s_tmp117);
}

/* ---- register-style devices (DPS368, TMP117) ---------------------------------- */
static esp_err_t reg_read(i2c_master_dev_handle_t dev, uint8_t reg, uint8_t *data, size_t len)
{
    return i2c_master_transmit_receive(dev, &reg, 1, data, len, I2C_TIMEOUT_MS);
}

static esp_err_t reg_write(i2c_master_dev_handle_t dev, uint8_t reg, uint8_t value)
{
    const uint8_t tx[2] = {reg, value};
    return i2c_master_transmit(dev, tx, sizeof(tx), I2C_TIMEOUT_MS);
}

static esp_err_t dps368_wait(uint8_t mask, uint32_t timeout_ms)
{
    for (uint32_t waited = 0; waited <= timeout_ms; waited += 5) {
        uint8_t status;
        ESP_RETURN_ON_ERROR(reg_read(s_dps368, DPS368_REG_MEAS_CFG, &status, 1), TAG, "dps368 status");
        if ((status & mask) == mask) {
            return ESP_OK;
        }
        delay_at_least_ms(5);
    }
    return ESP_ERR_TIMEOUT;
}

esp_err_t dps368_measure(float *pressure_pa, float *temperature_c)
{
    /* Coefficients and configuration are re-read and re-written on every wake: 25 bytes of I2C,
     * and nothing depends on state surviving in the sensor. */
    ESP_RETURN_ON_ERROR(dps368_wait(0xC0, 100), TAG, "dps368 not ready");
    uint8_t raw[DPS368_COEF_LEN], source, value[3];
    ESP_RETURN_ON_ERROR(reg_read(s_dps368, DPS368_REG_COEF, raw, sizeof(raw)), TAG, "dps368 coef");
    ESP_RETURN_ON_ERROR(reg_read(s_dps368, DPS368_REG_COEF_SRCE, &source, 1), TAG, "dps368 source");
    dps368_coef_t coef;
    dps368_parse_coef(raw, &coef);
    ESP_RETURN_ON_ERROR(reg_write(s_dps368, DPS368_REG_PRS_CFG, DPS368_OSR_PRESSURE), TAG, "prs cfg");
    ESP_RETURN_ON_ERROR(reg_write(s_dps368, DPS368_REG_TMP_CFG, dps368_tmp_cfg(source, DPS368_OSR_TEMPERATURE)),
                        TAG, "tmp cfg");
    ESP_RETURN_ON_ERROR(reg_write(s_dps368, DPS368_REG_CFG,
                                  dps368_shift_bits(DPS368_OSR_PRESSURE, DPS368_OSR_TEMPERATURE)), TAG, "cfg");

    for (int i = 0; i < DPS368_TEMP_FIX_LEN; i++) {    /* Infineon's temperature fix; harmless if not needed */
        ESP_RETURN_ON_ERROR(reg_write(s_dps368, dps368_temp_fix[i][0], dps368_temp_fix[i][1]), TAG, "temp fix");
    }
    ESP_RETURN_ON_ERROR(reg_write(s_dps368, DPS368_REG_MEAS_CFG, DPS368_MEAS_TEMPERATURE), TAG, "start t");
    ESP_RETURN_ON_ERROR(dps368_wait(0x20, 50), TAG, "dps368 temperature");
    ESP_RETURN_ON_ERROR(reg_read(s_dps368, DPS368_REG_TMP_B2, value, 3), TAG, "read t");
    const int32_t raw_t = dps368_raw24(value);
    ESP_RETURN_ON_ERROR(reg_write(s_dps368, DPS368_REG_MEAS_CFG, DPS368_MEAS_PRESSURE), TAG, "start p");
    ESP_RETURN_ON_ERROR(dps368_wait(0x10, 100), TAG, "dps368 pressure");
    ESP_RETURN_ON_ERROR(reg_read(s_dps368, DPS368_REG_PRS_B2, value, 3), TAG, "read p");
    const int32_t raw_p = dps368_raw24(value);

    const int32_t kt = dps368_scale_factor(DPS368_OSR_TEMPERATURE), kp = dps368_scale_factor(DPS368_OSR_PRESSURE);
    *temperature_c = dps368_temperature_c(&coef, raw_t, kt);
    *pressure_pa = dps368_pressure_pa(&coef, raw_p, raw_t, kp, kt);
    return ESP_OK;
}

esp_err_t tmp117_start(void)
{
    const uint8_t tx[3] = {TMP117_REG_CONFIG, TMP117_CONFIG_ONE_SHOT_AVG8 >> 8, TMP117_CONFIG_ONE_SHOT_AVG8 & 0xFF};
    return i2c_master_transmit(s_tmp117, tx, sizeof(tx), I2C_TIMEOUT_MS);
}

esp_err_t tmp117_read(float *temperature_c)
{
    uint8_t rx[2];
    for (int attempt = 0; attempt < 10; attempt++) {
        ESP_RETURN_ON_ERROR(reg_read(s_tmp117, TMP117_REG_CONFIG, rx, 2), TAG, "tmp117 config");
        if (tmp117_data_ready((uint16_t)((rx[0] << 8) | rx[1]))) {
            ESP_RETURN_ON_ERROR(reg_read(s_tmp117, TMP117_REG_TEMPERATURE, rx, 2), TAG, "tmp117 data");
            *temperature_c = tmp117_temperature_c((uint16_t)((rx[0] << 8) | rx[1]));
            return ESP_OK;
        }
        delay_at_least_ms(10);
    }
    return ESP_ERR_TIMEOUT;
}

static esp_err_t scd41_command(uint16_t command, uint32_t wait_ms)
{
    uint8_t tx[2];
    scd4x_encode_command(command, tx);
    esp_err_t err = i2c_master_transmit(s_scd41, tx, sizeof(tx), I2C_TIMEOUT_MS);
    if (wait_ms) {
        delay_at_least_ms(wait_ms);
    }
    return err;
}

static esp_err_t scd41_write(uint16_t command, uint16_t argument)
{
    uint8_t tx[5];
    scd4x_encode_command_arg(command, argument, tx);
    esp_err_t err = i2c_master_transmit(s_scd41, tx, sizeof(tx), I2C_TIMEOUT_MS);
    delay_at_least_ms(2);
    return err;
}

esp_err_t scd41_configure(uint32_t interval_seconds, uint16_t fresh_air_ppm)
{
    /* The sensor may still be in periodic mode after an MCU-only reset. */
    scd41_command(SCD4X_CMD_WAKE_UP, 30);
    ESP_RETURN_ON_ERROR(scd41_command(SCD4X_CMD_STOP_PERIODIC, 500), TAG, "stop periodic");
    ESP_RETURN_ON_ERROR(scd41_write(SCD4X_CMD_SET_ASC_ENABLED, 1), TAG, "asc on");
    /* Self-calibration looks for the lowest reading over these windows (2 days, then weekly);
     * the parameters are counted in single shots, so they depend on our interval. */
    ESP_RETURN_ON_ERROR(scd41_write(SCD4X_CMD_SET_ASC_INITIAL_PERIOD,
                                    scd4x_asc_period_param(44, interval_seconds)), TAG, "asc initial");
    ESP_RETURN_ON_ERROR(scd41_write(SCD4X_CMD_SET_ASC_TARGET, scd4x_fresh_air_ppm(fresh_air_ppm)), TAG, "asc target");
    return scd41_write(SCD4X_CMD_SET_ASC_STANDARD_PERIOD, scd4x_asc_period_param(156, interval_seconds));
}

esp_err_t scd41_forced_recalibration(uint16_t reference_ppm, int16_t *correction_ppm)
{
    ESP_RETURN_ON_ERROR(scd41_command(SCD4X_CMD_STOP_PERIODIC, 500), TAG, "stop");
    uint8_t tx[5], rx[3];
    scd4x_encode_command_arg(SCD4X_CMD_FORCED_RECALIBRATION, reference_ppm, tx);
    ESP_RETURN_ON_ERROR(i2c_master_transmit(s_scd41, tx, sizeof(tx), I2C_TIMEOUT_MS), TAG, "frc cmd");
    vTaskDelay(pdMS_TO_TICKS(400));
    ESP_RETURN_ON_ERROR(i2c_master_receive(s_scd41, rx, sizeof(rx), I2C_TIMEOUT_MS), TAG, "frc result");
    uint16_t word;
    if (!sensirion_decode_word(rx, &word)) {
        return ESP_ERR_INVALID_CRC;
    }
    return scd4x_frc_correction(word, correction_ppm) ? ESP_OK : ESP_FAIL;
}

esp_err_t scd41_set_ambient_pressure(uint16_t hpa)
{
    return scd41_write(SCD4X_CMD_SET_AMBIENT_PRESSURE, hpa);
}

esp_err_t scd41_start_single_shot(void)
{
    return scd41_command(SCD4X_CMD_MEASURE_SINGLE_SHOT, 0);
}

esp_err_t scd41_read(scd4x_reading_t *out)
{
    uint8_t tx[2], rx[9];
    scd4x_encode_command(SCD4X_CMD_READ_MEASUREMENT, tx);
    ESP_RETURN_ON_ERROR(i2c_master_transmit(s_scd41, tx, sizeof(tx), I2C_TIMEOUT_MS), TAG, "read cmd");
    delay_at_least_ms(2);
    ESP_RETURN_ON_ERROR(i2c_master_receive(s_scd41, rx, sizeof(rx), I2C_TIMEOUT_MS), TAG, "read data");
    return scd4x_decode_measurement(rx, out) ? ESP_OK : ESP_ERR_INVALID_CRC;
}

esp_err_t sht40_measure(sht4x_reading_t *out)
{
    const uint8_t command = SHT4X_CMD_MEASURE_HIGH_PRECISION;
    uint8_t rx[6];
    ESP_RETURN_ON_ERROR(i2c_master_transmit(s_sht40, &command, 1, I2C_TIMEOUT_MS), TAG, "sht40 cmd");
    delay_at_least_ms(10);
    ESP_RETURN_ON_ERROR(i2c_master_receive(s_sht40, rx, sizeof(rx), I2C_TIMEOUT_MS), TAG, "sht40 data");
    return sht4x_decode_measurement(rx, out) ? ESP_OK : ESP_ERR_INVALID_CRC;
}

/* ---- SPS30 over UART ----------------------------------------------------------- */
static bool s_uart_ready;

static esp_err_t sps30_transfer(uint8_t command, const uint8_t *data, uint8_t length, sps30_frame_t *reply)
{
    uint8_t tx[SPS30_MAX_FRAME], rx[SPS30_MAX_FRAME];
    size_t tx_len = sps30_encode(command, data, length, tx, sizeof(tx));
    uart_flush_input(PM_UART_NUM);
    uart_write_bytes(PM_UART_NUM, tx, tx_len);
    size_t got = 0;
    int flags = 0;
    TickType_t deadline = xTaskGetTickCount() + pdMS_TO_TICKS(200);
    while (flags < 2 && got < sizeof(rx) && xTaskGetTickCount() < deadline) {
        uint8_t byte;
        if (uart_read_bytes(PM_UART_NUM, &byte, 1, pdMS_TO_TICKS(20)) == 1) {
            if (byte == 0x7E) {
                flags++;
            }
            if (flags) {                  /* drop noise before the start flag */
                rx[got++] = byte;
            }
        }
    }
    if (flags < 2) {
        return ESP_ERR_TIMEOUT;
    }
    sps30_status_t status = sps30_decode(rx, got, reply);
    if (status != SPS30_OK) {
        ESP_LOGW(TAG, "SPS30 command 0x%02x: status %d, state 0x%02x", command, status, reply->state);
        return ESP_ERR_INVALID_RESPONSE;
    }
    return ESP_OK;
}

esp_err_t sps30_power_on(void)
{
    if (!s_uart_ready) {
        const uart_config_t config = {
            .baud_rate = SPS30_BAUD_RATE,
            .data_bits = UART_DATA_8_BITS,
            .parity = UART_PARITY_DISABLE,
            .stop_bits = UART_STOP_BITS_1,
            .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
            .source_clk = UART_SCLK_DEFAULT,
        };
        ESP_RETURN_ON_ERROR(uart_driver_install(PM_UART_NUM, 256, 0, 0, NULL, 0), TAG, "uart install");
        ESP_RETURN_ON_ERROR(uart_param_config(PM_UART_NUM, &config), TAG, "uart config");
        s_uart_ready = true;
    }
    power_pm_rail(true);
    ESP_RETURN_ON_ERROR(uart_set_pin(PM_UART_NUM, PIN_PM_TX, PIN_PM_RX, UART_PIN_NO_CHANGE,
                                     UART_PIN_NO_CHANGE), TAG, "uart pins");
    vTaskDelay(pdMS_TO_TICKS(1200));      /* 5 V rail ramp plus the sensor's 1 s start-up */
    return ESP_OK;
}

esp_err_t sps30_start(void)
{
    static const uint8_t args[] = {0x01, 0x03};
    sps30_frame_t reply;
    return sps30_transfer(SPS30_CMD_START_MEASUREMENT, args, sizeof(args), &reply);
}

esp_err_t sps30_read(sps30_reading_t *out)
{
    sps30_frame_t reply;
    ESP_RETURN_ON_ERROR(sps30_transfer(SPS30_CMD_READ_MEASUREMENT, NULL, 0, &reply), TAG, "sps30 read");
    return sps30_decode_reading(&reply, out) ? ESP_OK : ESP_ERR_NOT_FOUND;
}

esp_err_t sps30_clean_fan(void)
{
    sps30_frame_t reply;
    ESP_RETURN_ON_ERROR(sps30_transfer(SPS30_CMD_FAN_CLEANING, NULL, 0, &reply), TAG, "fan clean");
    vTaskDelay(pdMS_TO_TICKS(10500));
    return ESP_OK;
}

void sps30_power_off(void)
{
    sps30_frame_t reply;
    sps30_transfer(SPS30_CMD_STOP_MEASUREMENT, NULL, 0, &reply);
    /* Park both UART pins low before the rail drops, so nothing back-feeds the unpowered sensor
     * through its input protection. */
    gpio_set_direction(PIN_PM_TX, GPIO_MODE_OUTPUT);
    gpio_set_level(PIN_PM_TX, 0);
    gpio_set_direction(PIN_PM_RX, GPIO_MODE_INPUT);
    gpio_set_pull_mode(PIN_PM_RX, GPIO_PULLDOWN_ONLY);
    power_pm_rail(false);
}
