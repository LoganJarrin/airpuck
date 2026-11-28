#include "airpuck/sps30.h"
#include "check.h"

/* Builds a sensor-to-host frame the way the SPS30 does (with byte stuffing). */
static size_t miso(uint8_t cmd, uint8_t state, const uint8_t *data, uint8_t len, uint8_t *out)
{
    uint8_t raw[80];
    size_t n = 0, pos = 0;
    raw[n++] = 0x00;
    raw[n++] = cmd;
    raw[n++] = state;
    raw[n++] = len;
    for (uint8_t i = 0; i < len; i++) {
        raw[n++] = data[i];
    }
    uint8_t sum = 0;
    for (size_t i = 0; i < n; i++) {
        sum = (uint8_t)(sum + raw[i]);
    }
    raw[n++] = (uint8_t)~sum;
    out[pos++] = 0x7E;
    for (size_t i = 0; i < n; i++) {
        uint8_t b = raw[i];
        if (b == 0x7E || b == 0x7D || b == 0x11 || b == 0x13) {
            out[pos++] = 0x7D;
            out[pos++] = b ^ 0x20;
        } else {
            out[pos++] = b;
        }
    }
    out[pos++] = 0x7E;
    return pos;
}

static void put_float(uint8_t *p, float value)
{
    uint32_t bits;
    memcpy(&bits, &value, 4);
    p[0] = (uint8_t)(bits >> 24);
    p[1] = (uint8_t)(bits >> 16);
    p[2] = (uint8_t)(bits >> 8);
    p[3] = (uint8_t)bits;
}

void test_sps30(void)
{
    uint8_t buf[SPS30_MAX_FRAME];

    /* datasheet: start measurement = 7E 00 00 02 01 03 F9 7E */
    const uint8_t start[] = {0x7E, 0x00, 0x00, 0x02, 0x01, 0x03, 0xF9, 0x7E};
    CHECK_EQ(sps30_encode_start(buf, sizeof(buf)), sizeof(start));
    CHECK_BYTES(buf, start, sizeof(start));

    /* the wake-up command byte 0x11 (XON) must be stuffed as 7D 31 */
    const uint8_t wake[] = {0x7E, 0x00, 0x7D, 0x31, 0x00, 0xEE, 0x7E};
    CHECK_EQ(sps30_encode(SPS30_CMD_WAKE_UP, NULL, 0, buf, sizeof(buf)), sizeof(wake));
    CHECK_BYTES(buf, wake, sizeof(wake));

    CHECK_EQ(sps30_encode(SPS30_CMD_STOP_MEASUREMENT, NULL, 0, buf, 4), 0);   /* buffer too small */

    /* empty acknowledge: 7E 00 00 00 00 FF 7E */
    const uint8_t ack[] = {0x7E, 0x00, 0x00, 0x00, 0x00, 0xFF, 0x7E};
    sps30_frame_t frame;
    CHECK_EQ(sps30_decode(ack, sizeof(ack), &frame), SPS30_OK);
    CHECK_EQ(frame.command, 0x00);
    CHECK_EQ(frame.length, 0);

    /* a full measurement, with values chosen so stuffing occurs inside the payload */
    uint8_t payload[40] = {0};
    put_float(&payload[0], 3.5f);
    put_float(&payload[4], 12.25f);
    put_float(&payload[8], 14.0f);
    put_float(&payload[12], 17.0f);        /* 0x41880000 */
    put_float(&payload[36], 0.55f);
    payload[20] = 0x7E;                    /* force stuffing in a number-concentration field */
    payload[21] = 0x13;
    size_t len = miso(SPS30_CMD_READ_MEASUREMENT, 0, payload, 40, buf);
    CHECK(len > 47);                       /* stuffed bytes make the frame longer */
    CHECK_EQ(sps30_decode(buf, len, &frame), SPS30_OK);
    sps30_reading_t reading;
    CHECK(sps30_decode_reading(&frame, &reading));
    CHECK_NEAR(reading.pm1_0, 3.5, 1e-6);
    CHECK_NEAR(reading.pm2_5, 12.25, 1e-6);
    CHECK_NEAR(reading.pm4_0, 14.0, 1e-6);
    CHECK_NEAR(reading.pm10, 17.0, 1e-6);
    CHECK_NEAR(reading.typical_size_um, 0.55, 1e-6);

    /* "no new data" (length 0) is not a reading */
    len = miso(SPS30_CMD_READ_MEASUREMENT, 0, NULL, 0, buf);
    CHECK_EQ(sps30_decode(buf, len, &frame), SPS30_OK);
    CHECK(!sps30_decode_reading(&frame, &reading));

    /* error paths */
    len = miso(SPS30_CMD_READ_MEASUREMENT, 0, payload, 40, buf);
    buf[6] ^= 0x01;
    CHECK_EQ(sps30_decode(buf, len, &frame), SPS30_ERR_CHECKSUM);
    len = miso(SPS30_CMD_START_MEASUREMENT, 0x43, NULL, 0, buf);   /* command not allowed in state */
    CHECK_EQ(sps30_decode(buf, len, &frame), SPS30_ERR_DEVICE);
    CHECK_EQ(frame.state, 0x43);
    CHECK_EQ(sps30_decode(ack, sizeof(ack) - 1, &frame), SPS30_ERR_FRAMING);   /* missing stop */
    const uint8_t short_len[] = {0x7E, 0x00, 0x03, 0x00, 0x05, 0xF7, 0x7E};    /* claims 5 data bytes */
    CHECK_EQ(sps30_decode(short_len, sizeof(short_len), &frame), SPS30_ERR_LENGTH);
    const uint8_t bad_escape[] = {0x7E, 0x00, 0x00, 0x00, 0x00, 0x7D, 0x7E};   /* escape at the end */
    CHECK_EQ(sps30_decode(bad_escape, sizeof(bad_escape), &frame), SPS30_ERR_FRAMING);
    const uint8_t inner_flag[] = {0x7E, 0x00, 0x7E, 0x00, 0x00, 0xFF, 0x7E};
    CHECK_EQ(sps30_decode(inner_flag, sizeof(inner_flag), &frame), SPS30_ERR_FRAMING);
}
