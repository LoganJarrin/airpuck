#include "airpuck/command.h"

#include <string.h>

#define MAX_FIELDS 3

static int hex_digit(char c)
{
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'a' && c <= 'f') {
        return c - 'a' + 10;
    }
    if (c >= 'A' && c <= 'F') {
        return c - 'A' + 10;
    }
    return -1;
}

/* Decodes `len` hex characters into out (len / 2 bytes). False on odd length or a bad digit. */
static bool unhex(const char *text, size_t len, uint8_t *out, size_t cap)
{
    if (len % 2 != 0 || len / 2 > cap) {
        return false;
    }
    for (size_t i = 0; i < len; i += 2) {
        int hi = hex_digit(text[i]), lo = hex_digit(text[i + 1]);
        if (hi < 0 || lo < 0) {
            return false;
        }
        out[i / 2] = (uint8_t)(hi << 4 | lo);
    }
    return true;
}

/* Splits on single spaces; a trailing CR is ignored. Returns the field count, or -1 on an empty
 * field (two spaces in a row) or too many fields. */
static int split(const char *line, const char *start[MAX_FIELDS + 1], size_t len[MAX_FIELDS + 1])
{
    size_t total = strlen(line);
    while (total > 0 && (line[total - 1] == '\r' || line[total - 1] == '\n')) {
        total--;
    }
    int count = 0;
    size_t i = 0;
    while (i < total) {
        if (count > MAX_FIELDS) {
            return -1;
        }
        size_t j = i;
        while (j < total && line[j] != ' ') {
            j++;
        }
        if (j == i) {
            return -1;
        }
        start[count] = line + i;
        len[count] = j - i;
        count++;
        i = j + 1;
        if (j < total && i == total) {
            return -1;                        /* trailing space */
        }
    }
    return count;
}

static bool keyword(const char *start, size_t len, const char *word)
{
    return len == strlen(word) && memcmp(start, word, len) == 0;
}

static command_result_t field(const char *start, size_t len, uint8_t *out, size_t *out_len)
{
    if (!unhex(start, len, out, CMD_FIELD_MAX)) {
        return CMD_ERR_SYNTAX;
    }
    *out_len = len / 2;
    out[*out_len] = 0;
    return CMD_OK;
}

static bool all_hex(const uint8_t *s, size_t len)
{
    for (size_t i = 0; i < len; i++) {
        if (hex_digit((char)s[i]) < 0) {
            return false;
        }
    }
    return true;
}

static bool has_nul(const uint8_t *s, size_t len)
{
    return memchr(s, 0, len) != NULL;
}

static command_result_t check_values(const command_t *c)
{
    /* text fields end up as C strings: a NUL inside would silently cut them short */
    bool b_is_text = c->kind == CMD_WIFI;
    if (has_nul(c->a, c->a_len) || (b_is_text && has_nul(c->b, c->b_len))) {
        return CMD_ERR_VALUE;
    }
    switch (c->kind) {
    case CMD_WIFI: {
        bool passphrase = c->b_len >= 8 && c->b_len <= 63;
        bool raw_key = c->b_len == 64 && all_hex(c->b, c->b_len);
        return c->a_len >= 1 && c->a_len <= 32 && (c->b_len == 0 || passphrase || raw_key) ? CMD_OK : CMD_ERR_VALUE;
    }
    case CMD_MQTT:
        if (c->a_len == 0) {
            return CMD_OK;
        }
        return strncmp((const char *)c->a, "mqtt://", 7) == 0 || strncmp((const char *)c->a, "mqtts://", 8) == 0
                   ? CMD_OK : CMD_ERR_VALUE;
    case CMD_PSK:
        if (c->a_len == 0) {
            return CMD_OK;
        }
        return c->a_len <= 64 && c->b_len >= 16 && c->b_len <= 64 ? CMD_OK : CMD_ERR_VALUE;
    default:
        return CMD_OK;
    }
}

command_result_t command_parse(const char *line, command_t *out)
{
    const char *start[MAX_FIELDS + 1];
    size_t len[MAX_FIELDS + 1];
    memset(out, 0, sizeof(*out));
    int n = split(line, start, len);
    if (n <= 0) {
        return CMD_ERR_SYNTAX;
    }
    int min_args = 0, max_args = 0;
    if (keyword(start[0], len[0], "WIFI")) {
        out->kind = CMD_WIFI, min_args = 1, max_args = 2;
    } else if (keyword(start[0], len[0], "MQTT")) {
        out->kind = CMD_MQTT, min_args = 0, max_args = 1;
    } else if (keyword(start[0], len[0], "PSK")) {
        out->kind = CMD_PSK, min_args = 0, max_args = 2;
    } else if (keyword(start[0], len[0], "STATUS")) {
        out->kind = CMD_STATUS;
    } else if (keyword(start[0], len[0], "DONE")) {
        out->kind = CMD_DONE;
    } else {
        return CMD_ERR_SYNTAX;
    }
    int args = n - 1;
    if (args < min_args || args > max_args || (out->kind == CMD_PSK && args == 1)) {
        return CMD_ERR_SYNTAX;
    }
    if (args >= 1 && field(start[1], len[1], out->a, &out->a_len) != CMD_OK) {
        return CMD_ERR_SYNTAX;
    }
    if (args >= 2 && field(start[2], len[2], out->b, &out->b_len) != CMD_OK) {
        return CMD_ERR_SYNTAX;
    }
    return check_values(out);
}

const char *command_result_text(command_result_t result)
{
    switch (result) {
    case CMD_OK:
        return "OK";
    case CMD_ERR_VALUE:
        return "ERR value out of range";
    default:
        return "ERR syntax";
    }
}

bool ota_offer_parse(const char *text, ota_offer_t *out)
{
    const char *space = strchr(text, ' ');
    if (space == NULL || strncmp(text, "https://", 8) != 0) {
        return false;
    }
    size_t url_len = (size_t)(space - text);
    const char *hash = space + 1;
    size_t hash_len = strlen(hash);
    while (hash_len > 0 && (hash[hash_len - 1] == '\r' || hash[hash_len - 1] == '\n')) {
        hash_len--;
    }
    if (url_len > OTA_URL_MAX || hash_len != 64 || !unhex(hash, hash_len, out->sha256, sizeof(out->sha256))) {
        return false;
    }
    memcpy(out->url, text, url_len);
    out->url[url_len] = '\0';
    return true;
}
