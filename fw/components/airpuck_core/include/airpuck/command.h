/* Line protocol for setting the device up over the USB cable, and the over-the-air update offer.
 *
 * Setup commands, one per line (the host tool tools/provision.py writes them):
 *   WIFI <ssid-hex> [<password-hex>]     Wi-Fi network (password empty for an open network)
 *   MQTT [<uri-hex>]                     broker URI, mqtt:// or mqtts://; no argument clears it
 *   PSK [<identity-hex> <key-hex>]       TLS pre-shared key for the broker; no arguments remove it
 *   STATUS                               report what is configured (never the secrets)
 *   DONE                                 leave setup and restart
 * Values are hex so that any byte, including spaces, survives. The device answers each line with
 * "OK" or "ERR <reason>". */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define CMD_FIELD_MAX 128

typedef enum {
    CMD_WIFI,
    CMD_MQTT,
    CMD_PSK,
    CMD_STATUS,
    CMD_DONE,
} command_kind_t;

typedef enum {
    CMD_OK = 0,
    CMD_ERR_SYNTAX,           /* unknown keyword, bad hex, wrong number of fields */
    CMD_ERR_VALUE,            /* well formed, but a value is out of range */
} command_result_t;

typedef struct {
    command_kind_t kind;
    uint8_t a[CMD_FIELD_MAX + 1];  /* first field (SSID, URI, PSK identity); NUL-terminated */
    size_t a_len;
    uint8_t b[CMD_FIELD_MAX + 1];  /* second field (password, PSK key); NUL-terminated */
    size_t b_len;
} command_t;

command_result_t command_parse(const char *line, command_t *out);
const char *command_result_text(command_result_t result);

#define OTA_URL_MAX 256

typedef struct {
    char url[OTA_URL_MAX + 1];
    uint8_t sha256[32];
} ota_offer_t;

/* "<https-url> <sha256-hex>": the only accepted form of an update offer. */
bool ota_offer_parse(const char *text, ota_offer_t *out);

#ifdef __cplusplus
}
#endif
