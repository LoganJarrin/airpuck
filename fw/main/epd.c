#include "epd.h"

#include "board.h"
#include "delay.h"
#include "driver/spi_master.h"
#include "esp_check.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "epd";
#define BUSY_TIMEOUT_MS 8000

/* SSD1681 commands */
#define CMD_DRIVER_OUTPUT   0x01
#define CMD_DEEP_SLEEP      0x10
#define CMD_DATA_ENTRY      0x11
#define CMD_SW_RESET        0x12
#define CMD_TEMP_SENSOR     0x18
#define CMD_MASTER_ACTIVATE 0x20
#define CMD_UPDATE_CTRL2    0x22
#define CMD_WRITE_RAM_BW    0x24
#define CMD_WRITE_RAM_OLD   0x26
#define CMD_BORDER          0x3C
#define CMD_RAM_X_RANGE     0x44
#define CMD_RAM_Y_RANGE     0x45
#define CMD_RAM_X_COUNTER   0x4E
#define CMD_RAM_Y_COUNTER   0x4F

static spi_device_handle_t s_spi;

static esp_err_t send(bool is_data, const uint8_t *bytes, size_t length)
{
    spi_transaction_t t = {.length = length * 8, .tx_buffer = bytes};
    gpio_set_level(PIN_EPD_DC, is_data ? 1 : 0);
    return spi_device_polling_transmit(s_spi, &t);
}

static esp_err_t command(uint8_t cmd, const uint8_t *data, size_t length)
{
    ESP_RETURN_ON_ERROR(send(false, &cmd, 1), TAG, "cmd 0x%02x", cmd);
    return length ? send(true, data, length) : ESP_OK;
}

static esp_err_t wait_idle(void)
{
    TickType_t deadline = xTaskGetTickCount() + pdMS_TO_TICKS(BUSY_TIMEOUT_MS);
    while (gpio_get_level(PIN_EPD_BUSY)) {
        if (xTaskGetTickCount() > deadline) {
            ESP_LOGE(TAG, "panel stayed busy: is the display plugged in?");
            return ESP_ERR_TIMEOUT;
        }
        delay_at_least_ms(10);
    }
    return ESP_OK;
}

static void hardware_reset(void)
{
    gpio_set_level(PIN_EPD_RST, 0);
    delay_at_least_ms(10);
    gpio_set_level(PIN_EPD_RST, 1);
    delay_at_least_ms(10);
}

esp_err_t epd_init(void)
{
    gpio_hold_dis(PIN_EPD_RST);
    gpio_hold_dis(PIN_EPD_CS);
    const gpio_config_t out = {
        .pin_bit_mask = BIT64(PIN_EPD_DC) | BIT64(PIN_EPD_RST),
        .mode = GPIO_MODE_OUTPUT,
    };
    ESP_RETURN_ON_ERROR(gpio_config(&out), TAG, "outputs");
    gpio_set_level(PIN_EPD_RST, 1);
    const gpio_config_t in = {
        .pin_bit_mask = BIT64(PIN_EPD_BUSY),
        .mode = GPIO_MODE_INPUT,
        .pull_down_en = GPIO_PULLDOWN_ENABLE,   /* reads idle if the panel is not connected */
    };
    ESP_RETURN_ON_ERROR(gpio_config(&in), TAG, "busy");

    const spi_bus_config_t bus = {
        .mosi_io_num = PIN_EPD_MOSI,
        .miso_io_num = -1,
        .sclk_io_num = PIN_EPD_SCK,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = FB_BYTES,
    };
    ESP_RETURN_ON_ERROR(spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO), TAG, "bus");
    const spi_device_interface_config_t dev = {
        .clock_speed_hz = 4 * 1000 * 1000,
        .mode = 0,
        .spics_io_num = PIN_EPD_CS,
        .queue_size = 1,
    };
    return spi_bus_add_device(SPI2_HOST, &dev, &s_spi);
}

static esp_err_t wake_and_configure(void)
{
    hardware_reset();                       /* also leaves deep sleep */
    ESP_RETURN_ON_ERROR(wait_idle(), TAG, "reset");
    ESP_RETURN_ON_ERROR(command(CMD_SW_RESET, NULL, 0), TAG, "sw reset");
    ESP_RETURN_ON_ERROR(wait_idle(), TAG, "sw reset");
    const uint8_t gates[] = {(FB_HEIGHT - 1) & 0xFF, (FB_HEIGHT - 1) >> 8, 0x00};
    ESP_RETURN_ON_ERROR(command(CMD_DRIVER_OUTPUT, gates, sizeof(gates)), TAG, "gates");
    const uint8_t entry = 0x03;             /* x and y both count up: row 0 is the top line */
    ESP_RETURN_ON_ERROR(command(CMD_DATA_ENTRY, &entry, 1), TAG, "entry mode");
    const uint8_t x_range[] = {0x00, FB_STRIDE - 1};
    ESP_RETURN_ON_ERROR(command(CMD_RAM_X_RANGE, x_range, sizeof(x_range)), TAG, "x range");
    const uint8_t y_range[] = {0x00, 0x00, (FB_HEIGHT - 1) & 0xFF, (FB_HEIGHT - 1) >> 8};
    ESP_RETURN_ON_ERROR(command(CMD_RAM_Y_RANGE, y_range, sizeof(y_range)), TAG, "y range");
    const uint8_t temp = 0x80;              /* built-in temperature sensor selects the waveform */
    return command(CMD_TEMP_SENSOR, &temp, 1);
}

static esp_err_t write_ram(uint8_t ram_command, const fb_t *fb)
{
    const uint8_t x = 0x00;
    const uint8_t y[] = {0x00, 0x00};
    ESP_RETURN_ON_ERROR(command(CMD_RAM_X_COUNTER, &x, 1), TAG, "x counter");
    ESP_RETURN_ON_ERROR(command(CMD_RAM_Y_COUNTER, y, sizeof(y)), TAG, "y counter");
    return command(ram_command, fb->px, FB_BYTES);
}

esp_err_t epd_show(const fb_t *fb, const fb_t *previous, bool full_refresh)
{
    ESP_RETURN_ON_ERROR(wake_and_configure(), TAG, "wake");
    if (!previous) {
        full_refresh = true;
    }
    const uint8_t border = full_refresh ? 0x05 : 0x80;       /* follow LUT / keep the border quiet */
    ESP_RETURN_ON_ERROR(command(CMD_BORDER, &border, 1), TAG, "border");
    ESP_RETURN_ON_ERROR(write_ram(CMD_WRITE_RAM_BW, fb), TAG, "ram");
    /* The "old image" RAM is what a partial refresh compares against. */
    ESP_RETURN_ON_ERROR(write_ram(CMD_WRITE_RAM_OLD, full_refresh ? fb : previous), TAG, "old ram");
    const uint8_t mode = full_refresh ? 0xF7 : 0xFF;         /* full / partial waveform from OTP */
    ESP_RETURN_ON_ERROR(command(CMD_UPDATE_CTRL2, &mode, 1), TAG, "update mode");
    ESP_RETURN_ON_ERROR(command(CMD_MASTER_ACTIVATE, NULL, 0), TAG, "activate");
    delay_at_least_ms(20);
    ESP_RETURN_ON_ERROR(wait_idle(), TAG, "refresh");
    const uint8_t sleep_mode = 0x01;                         /* deep sleep, RAM retained */
    return command(CMD_DEEP_SLEEP, &sleep_mode, 1);
}

void epd_hold_pins(void)
{
    gpio_set_level(PIN_EPD_RST, 1);
    gpio_hold_en(PIN_EPD_RST);
    gpio_hold_en(PIN_EPD_CS);
}
