/* Sensirion SPS30 over UART: SHDLC framing and payload decoding (no UART access here). */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SPS30_BAUD_RATE 115200

#define SPS30_CMD_START_MEASUREMENT 0x00
#define SPS30_CMD_STOP_MEASUREMENT  0x01
#define SPS30_CMD_READ_MEASUREMENT  0x03
#define SPS30_CMD_SLEEP             0x10
#define SPS30_CMD_WAKE_UP           0x11
#define SPS30_CMD_FAN_CLEANING      0x56
#define SPS30_CMD_DEVICE_INFO       0xD0
#define SPS30_CMD_RESET             0xD3

#define SPS30_MAX_DATA   64
#define SPS30_MAX_FRAME  (2 * (SPS30_MAX_DATA + 5) + 2) /* every byte stuffed, plus start/stop */

typedef struct {
    uint8_t command;
    uint8_t state;                 /* device error state; 0 = OK (bit 7 flags a device error) */
    uint8_t length;
    uint8_t data[SPS30_MAX_DATA];
} sps30_frame_t;

typedef struct {
    float pm1_0;                   /* mass concentration, ug/m3 */
    float pm2_5;
    float pm4_0;
    float pm10;
    float typical_size_um;
} sps30_reading_t;

typedef enum {
    SPS30_OK = 0,
    SPS30_ERR_FRAMING,             /* missing start/stop byte or bad stuffing */
    SPS30_ERR_LENGTH,
    SPS30_ERR_CHECKSUM,
    SPS30_ERR_DEVICE,              /* sensor returned a non-zero state byte */
} sps30_status_t;

/* Builds a host-to-sensor frame. Returns the frame size, or 0 if `cap` is too small. */
size_t sps30_encode(uint8_t command, const uint8_t *data, uint8_t length, uint8_t *out, size_t cap);

/* Convenience: "start measurement" with IEEE-754 float output. */
size_t sps30_encode_start(uint8_t *out, size_t cap);

/* Parses one complete sensor-to-host frame (start byte to stop byte inclusive). */
sps30_status_t sps30_decode(const uint8_t *in, size_t len, sps30_frame_t *frame);

/* Decodes the 40-byte "read measured values" payload (ten big-endian floats). */
bool sps30_decode_reading(const sps30_frame_t *frame, sps30_reading_t *out);

#ifdef __cplusplus
}
#endif
