#include "airpuck/tmp117.h"

float tmp117_temperature_c(uint16_t raw)
{
    return (float)(int16_t)raw * 0.0078125f;
}

bool tmp117_data_ready(uint16_t config)
{
    return (config & 0x2000) != 0;
}

bool tmp117_is_device(uint16_t device_id)
{
    return (device_id & 0x0FFF) == 0x0117;          /* the top four bits are the silicon revision */
}
