/* Short waits for sensor timing. vTaskDelay(pdMS_TO_TICKS(ms)) rounds down to whole ticks and can
 * return early by up to one tick, so a 2 ms wait could be no wait at all. These never wait less. */
#pragma once

#include <stdint.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static inline void delay_at_least_ms(uint32_t ms)
{
    vTaskDelay(pdMS_TO_TICKS(ms) + 1);
}
