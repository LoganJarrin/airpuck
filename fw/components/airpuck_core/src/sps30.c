#include "airpuck/sps30.h"

#include <string.h>

#define FRAME_BYTE 0x7E
#define ESCAPE_BYTE 0x7D

static bool needs_stuffing(uint8_t byte)
{
    return byte == 0x7E || byte == 0x7D || byte == 0x11 || byte == 0x13;
}

static bool put(uint8_t byte, bool stuff, uint8_t *out, size_t cap, size_t *pos)
{
    if (stuff && needs_stuffing(byte)) {
        if (*pos + 2 > cap) {
            return false;
        }
        out[(*pos)++] = ESCAPE_BYTE;
        out[(*pos)++] = byte ^ 0x20;
        return true;
    }
    if (*pos + 1 > cap) {
        return false;
    }
    out[(*pos)++] = byte;
    return true;
}

size_t sps30_encode(uint8_t command, const uint8_t *data, uint8_t length, uint8_t *out, size_t cap)
{
    size_t pos = 0;
    uint8_t sum = (uint8_t)(command + length);   /* address byte is always 0 */
    bool ok = put(FRAME_BYTE, false, out, cap, &pos) && put(0x00, true, out, cap, &pos) &&
              put(command, true, out, cap, &pos) && put(length, true, out, cap, &pos);
    for (uint8_t i = 0; ok && i < length; i++) {
        sum = (uint8_t)(sum + data[i]);
        ok = put(data[i], true, out, cap, &pos);
    }
    ok = ok && put((uint8_t)~sum, true, out, cap, &pos) && put(FRAME_BYTE, false, out, cap, &pos);
    return ok ? pos : 0;
}

size_t sps30_encode_start(uint8_t *out, size_t cap)
{
    static const uint8_t args[] = {0x01, 0x03};  /* sub-command 1, big-endian float output */
    return sps30_encode(SPS30_CMD_START_MEASUREMENT, args, sizeof(args), out, cap);
}

sps30_status_t sps30_decode(const uint8_t *in, size_t len, sps30_frame_t *frame)
{
    uint8_t raw[SPS30_MAX_DATA + 5];
    size_t count = 0;
    if (len < 7 || in[0] != FRAME_BYTE || in[len - 1] != FRAME_BYTE) {
        return SPS30_ERR_FRAMING;
    }
    for (size_t i = 1; i + 1 < len; i++) {
        uint8_t byte = in[i];
        if (byte == FRAME_BYTE) {
            return SPS30_ERR_FRAMING;
        }
        if (byte == ESCAPE_BYTE) {
            if (++i + 1 >= len) {
                return SPS30_ERR_FRAMING;
            }
            byte = in[i] ^ 0x20;
        }
        if (count >= sizeof(raw)) {
            return SPS30_ERR_LENGTH;
        }
        raw[count++] = byte;
    }
    /* raw = ADR CMD STATE LEN DATA... CHK */
    if (count < 5 || raw[3] != count - 5 || raw[3] > SPS30_MAX_DATA) {
        return SPS30_ERR_LENGTH;
    }
    uint8_t sum = 0;
    for (size_t i = 0; i + 1 < count; i++) {
        sum = (uint8_t)(sum + raw[i]);
    }
    if ((uint8_t)~sum != raw[count - 1]) {
        return SPS30_ERR_CHECKSUM;
    }
    frame->command = raw[1];
    frame->state = raw[2];
    frame->length = raw[3];
    memcpy(frame->data, &raw[4], frame->length);
    return frame->state ? SPS30_ERR_DEVICE : SPS30_OK;
}

static float be_float(const uint8_t *p)
{
    uint32_t bits = ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
    float value;
    memcpy(&value, &bits, sizeof(value));
    return value;
}

bool sps30_decode_reading(const sps30_frame_t *frame, sps30_reading_t *out)
{
    if (frame->command != SPS30_CMD_READ_MEASUREMENT || frame->length != 40) {
        return false;                           /* length 0 means "no new data yet" */
    }
    out->pm1_0 = be_float(&frame->data[0]);
    out->pm2_5 = be_float(&frame->data[4]);
    out->pm4_0 = be_float(&frame->data[8]);
    out->pm10 = be_float(&frame->data[12]);
    out->typical_size_um = be_float(&frame->data[36]);
    return true;
}
