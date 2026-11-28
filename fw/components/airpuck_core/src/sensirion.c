#include "airpuck/sensirion.h"

#include <math.h>

uint8_t sensirion_crc8(const uint8_t *data, size_t len)
{
    uint8_t crc = 0xFF;
    for (size_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (int bit = 0; bit < 8; bit++) {
            crc = (crc & 0x80) ? (uint8_t)((crc << 1) ^ 0x31) : (uint8_t)(crc << 1);
        }
    }
    return crc;
}

size_t scd4x_encode_command(uint16_t command, uint8_t out[2])
{
    out[0] = (uint8_t)(command >> 8);
    out[1] = (uint8_t)(command & 0xFF);
    return 2;
}

size_t scd4x_encode_command_arg(uint16_t command, uint16_t argument, uint8_t out[5])
{
    scd4x_encode_command(command, out);
    out[2] = (uint8_t)(argument >> 8);
    out[3] = (uint8_t)(argument & 0xFF);
    out[4] = sensirion_crc8(&out[2], 2);
    return 5;
}

bool sensirion_decode_word(const uint8_t in[3], uint16_t *word)
{
    if (sensirion_crc8(in, 2) != in[2]) {
        return false;
    }
    *word = (uint16_t)((in[0] << 8) | in[1]);
    return true;
}

bool scd4x_decode_measurement(const uint8_t in[9], scd4x_reading_t *out)
{
    uint16_t co2, raw_t, raw_rh;
    if (!sensirion_decode_word(&in[0], &co2) || !sensirion_decode_word(&in[3], &raw_t) ||
        !sensirion_decode_word(&in[6], &raw_rh)) {
        return false;
    }
    out->co2_ppm = co2;
    out->temperature_c = -45.0f + 175.0f * (float)raw_t / 65535.0f;
    out->humidity_rh = 100.0f * (float)raw_rh / 65535.0f;
    return true;
}

bool scd4x_data_ready(uint16_t status_word)
{
    return (status_word & 0x07FF) != 0;
}

uint16_t scd4x_asc_period_param(uint32_t target_hours, uint32_t interval_seconds)
{
    /* The sensor counts single shots: param = shots in the target period / 12 (shots per hour at
     * the 5-minute reference interval), rounded down to a multiple of 4. */
    if (interval_seconds == 0) {
        interval_seconds = 300;
    }
    uint32_t shots = target_hours * 3600u / interval_seconds;
    uint32_t param = (shots / 12u) & ~3u;
    if (param < 4u) {
        param = 4u;
    }
    return (uint16_t)(param > 0xFFFCu ? 0xFFFCu : param);
}

bool sht4x_decode_measurement(const uint8_t in[6], sht4x_reading_t *out)
{
    uint16_t raw_t, raw_rh;
    if (!sensirion_decode_word(&in[0], &raw_t) || !sensirion_decode_word(&in[3], &raw_rh)) {
        return false;
    }
    float rh = -6.0f + 125.0f * (float)raw_rh / 65535.0f;
    out->temperature_c = -45.0f + 175.0f * (float)raw_t / 65535.0f;
    out->humidity_rh = rh < 0.0f ? 0.0f : (rh > 100.0f ? 100.0f : rh);
    return true;
}

uint16_t scd4x_pressure_param(float pascal)
{
    if (!isfinite(pascal)) {
        return 1013;
    }
    float hpa = roundf(pascal / 100.0f);
    return (uint16_t)(hpa < 700.0f ? 700.0f : (hpa > 1200.0f ? 1200.0f : hpa));
}

bool scd4x_frc_correction(uint16_t word, int16_t *correction_ppm)
{
    if (word == 0xFFFF) {
        return false;
    }
    *correction_ppm = (int16_t)((int32_t)word - 0x8000);
    return true;
}

uint16_t scd4x_fresh_air_ppm(uint16_t configured_ppm)
{
    return configured_ppm >= 380 && configured_ppm <= 600 ? configured_ppm : SCD4X_FRESH_AIR_DEFAULT_PPM;
}

bool scd4x_frc_plausible(uint16_t measured_ppm, uint16_t reference_ppm)
{
    return measured_ppm + 100 >= reference_ppm && measured_ppm <= reference_ppm + 150;
}
