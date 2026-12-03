#include "airpuck/command.h"
#include "check.h"

void test_command(void)
{
    command_t c;

    /* Wi-Fi credentials, hex-encoded so any byte (spaces, quotes, UTF-8) survives the line protocol:
     * "Home Net" / "correct horse" */
    CHECK_EQ(command_parse("WIFI 486f6d65204e6574 636f727265637420686f727365", &c), CMD_OK);
    CHECK_EQ(c.kind, CMD_WIFI);
    CHECK_EQ(c.a_len, 8);
    CHECK_BYTES(c.a, "Home Net", 8);
    CHECK_EQ(c.b_len, 13);
    CHECK_BYTES(c.b, "correct horse", 13);
    CHECK_EQ(c.a[c.a_len], 0);                      /* both fields are NUL-terminated for the driver */
    CHECK_EQ(c.b[c.b_len], 0);

    /* an open network has no password */
    CHECK_EQ(command_parse("WIFI 43616665", &c), CMD_OK);
    CHECK_EQ(c.b_len, 0);

    /* Wi-Fi limits: SSID 1..32 bytes; WPA passphrase 8..63 characters or a 64-hex-digit key */
    CHECK_EQ(command_parse("WIFI  70617373776f7264", &c), CMD_ERR_SYNTAX);                /* empty SSID */
    CHECK_EQ(command_parse("WIFI 41 73686f7274", &c), CMD_ERR_VALUE);                    /* 5-char password */
    char line[300] = "WIFI ";
    for (int i = 0; i < 33; i++) {
        strcat(line, "41");
    }
    CHECK_EQ(command_parse(line, &c), CMD_ERR_VALUE);                                    /* 33-byte SSID */

    /* broker address: mqtt:// or mqtts:// only */
    CHECK_EQ(command_parse("MQTT 6d717474733a2f2f622e6578616d706c653a38383833", &c), CMD_OK);
    CHECK_EQ(c.kind, CMD_MQTT);
    CHECK_BYTES(c.a, "mqtts://b.example:8883", 22);
    CHECK_EQ(command_parse("MQTT 687474703a2f2f78", &c), CMD_ERR_VALUE);               /* http://x */
    CHECK_EQ(command_parse("MQTT", &c), CMD_OK);                                         /* clears it */
    CHECK_EQ(c.kind, CMD_MQTT);
    CHECK_EQ(c.a_len, 0);

    /* TLS pre-shared key: identity 1..64 bytes, key 16..64 bytes (128 to 512 bits) */
    CHECK_EQ(command_parse("PSK 6169727075636b 000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f",
                           &c), CMD_OK);
    CHECK_EQ(c.kind, CMD_PSK);
    CHECK_EQ(c.a_len, 7);
    CHECK_EQ(c.b_len, 32);
    CHECK_EQ(c.b[31], 0x1f);
    CHECK_EQ(command_parse("PSK 6169727075636b 0001020304050607", &c), CMD_ERR_VALUE);   /* 64-bit key */
    CHECK_EQ(command_parse("PSK", &c), CMD_OK);                                          /* removes it */
    CHECK_EQ(c.kind, CMD_PSK);
    CHECK_EQ(c.a_len, 0);

    /* text fields are stored as C strings, so an embedded NUL byte is refused rather than
     * silently truncating the value (the PSK key itself is binary and may contain zeros) */
    CHECK_EQ(command_parse("WIFI 41004243 3132333435363738", &c), CMD_ERR_VALUE);       /* SSID "A\0BC" */
    CHECK_EQ(command_parse("WIFI 41 3132330034353637", &c), CMD_ERR_VALUE);             /* password */
    CHECK_EQ(command_parse("MQTT 6d7174743a2f2f610062", &c), CMD_ERR_VALUE);            /* URI */
    CHECK_EQ(command_parse("PSK 6100 000102030405060708090a0b0c0d0e0f", &c), CMD_ERR_VALUE);
    CHECK_EQ(command_parse("PSK 61 000102030405060708090a0b0c0d0e0f", &c), CMD_OK);    /* zeros in the key are fine */

    /* keywords, hex and stray input */
    CHECK_EQ(command_parse("DONE", &c), CMD_OK);
    CHECK_EQ(c.kind, CMD_DONE);
    CHECK_EQ(command_parse("STATUS", &c), CMD_OK);
    CHECK_EQ(c.kind, CMD_STATUS);
    CHECK_EQ(command_parse("wifi 41 3132333435363738", &c), CMD_ERR_SYNTAX);            /* keywords are upper case */
    CHECK_EQ(command_parse("WIFI 4g", &c), CMD_ERR_SYNTAX);                              /* not hex */
    CHECK_EQ(command_parse("WIFI 414", &c), CMD_ERR_SYNTAX);                             /* odd length */
    CHECK_EQ(command_parse("WIFI 41 3132333435363738 extra", &c), CMD_ERR_SYNTAX);
    CHECK_EQ(command_parse("", &c), CMD_ERR_SYNTAX);
    CHECK_EQ(command_parse("REBOOT", &c), CMD_ERR_SYNTAX);
    CHECK_EQ(command_parse("WIFI 41 3132333435363738\r", &c), CMD_OK);                  /* CRLF line ends */

    /* replies the host tool reads back */
    CHECK(strcmp(command_result_text(CMD_OK), "OK") == 0);
    CHECK(strncmp(command_result_text(CMD_ERR_VALUE), "ERR", 3) == 0);
    CHECK(strncmp(command_result_text(CMD_ERR_SYNTAX), "ERR", 3) == 0);

    /* over-the-air update offer: an https URL and the image's SHA-256 */
    ota_offer_t offer;
    const char *good = "https://example.com/airpuck.bin "
                       "7cf263bf934191e137f7f0d2fb09a29d33d2191834ae1600dbf2b48bab5d7fc6";
    CHECK(ota_offer_parse(good, &offer));
    CHECK(strcmp(offer.url, "https://example.com/airpuck.bin") == 0);
    CHECK_EQ(offer.sha256[0], 0x7c);
    CHECK_EQ(offer.sha256[31], 0xc6);
    CHECK(!ota_offer_parse("http://example.com/a.bin "
                           "7cf263bf934191e137f7f0d2fb09a29d33d2191834ae1600dbf2b48bab5d7fc6", &offer));
    CHECK(!ota_offer_parse("https://example.com/a.bin 7cf263bf", &offer));
    CHECK(!ota_offer_parse("https://example.com/a.bin", &offer));
    CHECK(!ota_offer_parse("", &offer));
    char long_url[400] = "https://";
    for (int i = 0; i < 300; i++) {
        strcat(long_url, "a");
    }
    strcat(long_url, " 7cf263bf934191e137f7f0d2fb09a29d33d2191834ae1600dbf2b48bab5d7fc6");
    CHECK(!ota_offer_parse(long_url, &offer));
}
