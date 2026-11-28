/* AirPuck rev A pin map (ESP32-C6-MINI-1). See hw/airpuck.kicad_sch. */
#pragma once

#include "driver/gpio.h"

/* GPIO0..7 are LP pads: usable as ADC inputs and as deep-sleep wake sources. */
#define PIN_VBAT_SENSE   GPIO_NUM_0    /* ADC1_CH0, battery voltage / 2 */
#define PIN_BUTTON       GPIO_NUM_1    /* user button to GND, 100k pull-up */
#define PIN_PGOOD_N      GPIO_NUM_2    /* charger: low while USB power is valid */
#define PIN_CHG_N        GPIO_NUM_3    /* charger: low while charging */
#define PIN_PM_RX        GPIO_NUM_4    /* UART1 RX  <- SPS30 TX */
#define PIN_PM_TX        GPIO_NUM_5    /* UART1 TX  -> SPS30 RX */
#define PIN_I2C_SDA      GPIO_NUM_6    /* SCD41, SHT45, DPS368, TMP117 */
#define PIN_I2C_SCL      GPIO_NUM_7
#define PIN_BOOT         GPIO_NUM_9    /* BOOT button (strap) */
#define PIN_PM_EN        GPIO_NUM_14   /* 5 V boost enable for the SPS30, 100k pull-down */
#define PIN_EPD_MOSI     GPIO_NUM_18
#define PIN_EPD_SCK      GPIO_NUM_19
#define PIN_EPD_CS       GPIO_NUM_20
#define PIN_EPD_DC       GPIO_NUM_21
#define PIN_EPD_RST      GPIO_NUM_22
#define PIN_EPD_BUSY     GPIO_NUM_23   /* high while the panel controller is busy */

#define VBAT_ADC_CHANNEL ADC_CHANNEL_0
#define VBAT_DIVIDER     2             /* 1M / 1M */

#define PM_UART_NUM      UART_NUM_1
#define I2C_FREQ_HZ      100000
