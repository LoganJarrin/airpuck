#include "airpuck/bthome.h"

#include <math.h>
#include <string.h>

#define OBJ_BATTERY     0x01 /* uint8, 1 %          */
#define OBJ_TEMPERATURE 0x02 /* sint16, 0.01 C      */
#define OBJ_HUMIDITY    0x03 /* uint16, 0.01 %      */
#define OBJ_PRESSURE    0x04 /* uint24, 0.01 hPa    */
#define OBJ_DEW_POINT   0x08 /* sint16, 0.01 C      */
#define OBJ_PM25        0x0D /* uint16, 1 ug/m3     */
#define OBJ_CO2         0x12 /* uint16, 1 ppm       */

static size_t put_u16(uint8_t *out, size_t pos, uint8_t id, uint16_t value)
{
    out[pos++] = id;
    out[pos++] = (uint8_t)(value & 0xFF);
    out[pos++] = (uint8_t)(value >> 8);
    return pos;
}

static uint16_t clamp_u16(float value)
{
    if (!(value > 0.0f)) {
        return 0;
    }
    return value >= 65535.0f ? 65535 : (uint16_t)lroundf(value);
}

size_t bthome_encode(const airpuck_readings_t *r, uint8_t out[BTHOME_MAX_SERVICE_DATA])
{
    size_t pos = 0;
    out[pos++] = 0x40;                             /* BTHome v2, no encryption, regular updates */
    out[pos++] = OBJ_BATTERY;
    out[pos++] = r->battery_percent > 100 ? 100 : r->battery_percent;
    if (r->climate_valid) {
        int16_t centi = (int16_t)lroundf(r->temperature_c * 100.0f);
        pos = put_u16(out, pos, OBJ_TEMPERATURE, (uint16_t)centi);
        pos = put_u16(out, pos, OBJ_HUMIDITY, clamp_u16(r->humidity_rh * 100.0f));
    }
    if (r->pm_valid) {
        pos = put_u16(out, pos, OBJ_PM25, clamp_u16(r->pm2_5));
    }
    if (r->co2_valid) {
        pos = put_u16(out, pos, OBJ_CO2, r->co2_ppm);
    }
    return pos;
}

size_t bthome_encode_extra(const airpuck_readings_t *r, uint8_t out[BTHOME_MAX_SERVICE_DATA])
{
    if (!r->pressure_valid && !r->climate_valid) {
        return 0;
    }
    size_t pos = 0;
    out[pos++] = 0x40;
    if (r->pressure_valid) {
        float centi = r->pressure_hpa * 100.0f;
        uint32_t value = !(centi > 0.0f) ? 0 : (centi >= 16777215.0f ? 0xFFFFFF : (uint32_t)lroundf(centi));
        out[pos++] = OBJ_PRESSURE;
        out[pos++] = (uint8_t)(value & 0xFF);
        out[pos++] = (uint8_t)((value >> 8) & 0xFF);
        out[pos++] = (uint8_t)(value >> 16);
    }
    if (r->climate_valid) {
        int16_t centi = (int16_t)lroundf(r->dew_point_c * 100.0f);
        pos = put_u16(out, pos, OBJ_DEW_POINT, (uint16_t)centi);
    }
    return pos;
}

static size_t build_adv(const uint8_t *service, size_t service_len, const char *name, uint8_t *out, size_t cap);

size_t bthome_build_adv_extra(const airpuck_readings_t *r, const char *name, uint8_t *out, size_t cap)
{
    uint8_t service[BTHOME_MAX_SERVICE_DATA];
    size_t service_len = bthome_encode_extra(r, service);
    return service_len == 0 ? 0 : build_adv(service, service_len, name, out, cap);
}

size_t bthome_build_adv(const airpuck_readings_t *r, const char *name, uint8_t *out, size_t cap)
{
    uint8_t service[BTHOME_MAX_SERVICE_DATA];
    return build_adv(service, bthome_encode(r, service), name, out, cap);
}

static size_t build_adv(const uint8_t *service, size_t service_len, const char *name, uint8_t *out, size_t cap)
{
    size_t name_len = strlen(name);
    size_t total = 3 + (4 + service_len) + (2 + name_len);
    if (total > cap || total > 31) {
        return 0;
    }
    size_t pos = 0;
    out[pos++] = 2;                                /* flags */
    out[pos++] = 0x01;
    out[pos++] = 0x06;                             /* LE general discoverable, BR/EDR unsupported */
    out[pos++] = (uint8_t)(3 + service_len);       /* service data, 16-bit UUID */
    out[pos++] = 0x16;
    out[pos++] = (uint8_t)(BTHOME_UUID16 & 0xFF);
    out[pos++] = (uint8_t)(BTHOME_UUID16 >> 8);
    memcpy(&out[pos], service, service_len);
    pos += service_len;
    out[pos++] = (uint8_t)(1 + name_len);          /* complete local name */
    out[pos++] = 0x09;
    memcpy(&out[pos], name, name_len);
    return pos + name_len;
}
