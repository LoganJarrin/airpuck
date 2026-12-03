# Post-quantum cryptography audit

Audited 2026-12-03 against the NIST PQC standards (FIPS 203 ML-KEM, 204 ML-DSA, 205 SLH-DSA),
following the December 2026 CISA/NSA/ONCD guidance. Scope: this repository (firmware source and its
generated build configuration, host scripts, CI) and the crypto libraries it uses. Out of scope and
unknown: the router, the MQTT broker and the services the scripts download from. Nothing here makes
the system "quantum-safe".

## Summary

- No broken or deprecated cryptography (MD5, SHA-1, RSA below 2048 bits, TLS below 1.2, home-made
  crypto, hard-coded secrets) is used by the project's code.
- One harvest-now-decrypt-later exposure: Wi-Fi credentials sent over Bluetooth during setup are
  protected by X25519 key exchange. Whoever records a setup session and can later break X25519 can
  also brute-force the 8-digit setup PIN and recover the Wi-Fi password.
- The firmware's TLS library (mbedTLS 3.6.7, bundled with ESP-IDF 5.5.6) has no ML-KEM, so the
  device cannot negotiate post-quantum key exchange yet. Without over-the-air updates, any future
  crypto change needs a USB reflash.
- There are no long-lived signing roots (no secure boot, no update signing): no post-quantum
  migration debt, but no firmware integrity protection either.

## Cryptographic bill of materials

| Component | Where | Algorithm / library | Tier | Notes |
| --- | --- | --- | --- | --- |
| Wi-Fi setup over USB (default) | `fw/main/usb_setup.c`, `tools/provision.py` | none needed: wired, only in setup mode (button held) | none | Credentials never cross the radio |
| Wi-Fi setup over Bluetooth (opt-in, `AIRPUCK_PROV_BLE`) | `fw/main/provisioning.c` (`wifi_prov_mgr_start_provisioning`) | ESP-IDF protocomm security 1: X25519 ECDH, SHA-256 of the setup PIN, AES-256-CTR (key size confirmed in the ESP-IDF v5.5.6 source) | P0 when enabled | Carries long-lived Wi-Fi credentials; the PIN gives no protection once X25519 is broken. Off by default |
| Setup PIN | `fw/main/settings.c` (`settings_provisioning_pin`) | hardware RNG, 8 digits | none | Random per device; about 2 % modulo bias, irrelevant for a 5-minute window |
| MQTT client TLS | `fw/main/net_wifi.c` (`esp_mqtt_client_config_t`) | mbedTLS 3.6.7, TLS 1.3 and 1.2, ECDHE with RSA/ECDSA certificates, full public CA bundle | P2 data, P1 agility | No PQ key exchange in this mbedTLS |
| MQTT with a pre-shared key (option) | `fw/main/net_wifi.c` (`psk_hint_key`), `ESP_TLS_PSK_VERIFICATION` | TLS-PSK / ECDHE-PSK with a 128- to 512-bit key | none for recorded traffic | The symmetric key is mixed into the key schedule, so breaking ECDHE alone reveals nothing |
| Plaintext MQTT option | `fw/main/settings.c` (`settings_save_mqtt_uri`) | `mqtt://` accepted | classical gap | Sends the broker password unencrypted; documented as such, `mqtts://` recommended |
| Bluetooth broadcast | `fw/components/airpuck_core/src/bthome.c` | none (BTHome v2 unencrypted by design) | none | Public sensor readings |
| Bluetooth pairing | `fw/sdkconfig` (`BT_NIMBLE_SM_SC`) | ECDH P-256 | none | Compiled in but unused: advertising is non-connectable |
| Wi-Fi link | `fw/sdkconfig` (`ESP_WIFI_ENABLE_WPA3_SAE`) | WPA2-PSK (symmetric) or WPA3-SAE (elliptic curve) | P2 | Depends on the router |
| Stored credentials | NVS (`mqtt_uri`, `psk_key`, `prov_pin`, Wi-Fi store) | XTS-AES NVS encryption; key derived from a random HMAC key in eFuse block 5 (`NVS_SEC_KEY_PROTECT_USING_HMAC`) | none (PQ); classical caveat | Symmetric, and the HMAC key cannot be read back. Protects against a flash dump only: with secure boot off, someone with the USB port can flash firmware that has the chip decrypt it |
| Firmware updates | `fw/main/ota.c`, `fw/partitions.csv` (two app slots) | HTTPS download (mbedTLS, public CAs); SHA-256 match against the offer; offers accepted only over `mqtts://` and on USB power; rollback unless the image completes a cycle | P2 | The offer is trusted as far as the broker connection is (PSK or certificate); publish rights on `airpuck/<id>/ota` amount to firmware rights. No image signature, since secure boot is off |
| Firmware integrity | `fw/sdkconfig` (`SECURE_BOOT` off) | none | decision pending | The ESP32-C6 boot ROM supports only RSA-3072 or ECDSA secure boot; eFuse key digests are permanent |
| Host downloads | `tools/jlc.py`, `tools/fetch_libs.py` | Python with OpenSSL 3.0.15 | P2 | No X25519MLKEM768 (needs OpenSSL 3.5+); public data only |
| Toolchain downloads | `tools/install_router.sh`, `tools/build_firmware.sh` | curl/git with LibreSSL; SHA-256 pinned | P2 | Downloads are checked against pinned SHA-256 digests and an ESP-IDF commit hash |
| git / GitHub | SSH remote (`ssh.github.com:443`), Ed25519 user key | OpenSSH 10.6, key exchange mlkem768x25519-sha256 (verified 2026-12-03) | none (transport) | Hybrid post-quantum key exchange protects recorded sessions; the Ed25519 authentication key is classical but only matters live. The `gh` CLI still uses HTTPS with an OAuth token |
| CI | `.github/workflows/host-tests.yml` | read-only token, no secrets | none | `actions/checkout` pinned by tag, not commit |
| Releases | GitHub releases | `SHA256SUMS` attached | none | Hash-based integrity check for every release file |

## Risk tiers

- **Fix now (broken classical crypto):** no findings in project code.
- **P0 (harvest now, decrypt later; long-lived roots):** Wi-Fi setup over Bluetooth, now off by
  default (setup is over the USB cable). Also a decision for the future: a secure-boot key, once burned, cannot be changed to a post-quantum one
  on this chip.
- **P1 (crypto-agility blockers):** no ML-KEM in mbedTLS 3.6.7 (over-the-air updates now exist, so
  a library update can ship without USB once Espressif adds it). No buffer
  in the firmware would be outgrown by post-quantum key shares (about 1.2 KB for X25519MLKEM768,
  well inside mbedTLS's 16 KB record); ML-DSA certificate chains would be tight and are untested
  until mbedTLS supports them.
- **P2 (short-lived auth, track):** MQTT TLS, WPA3-SAE, host TLS, the GitHub token.
- **No known PQ exposure:** BTHome broadcast, setup PIN, unused Bluetooth pairing.

## Plan

**Phase 1, done (2026-12-03):**

- TLS 1.3 enabled for MQTT (`CONFIG_MBEDTLS_SSL_PROTO_TLS1_3`), the prerequisite for hybrid key
  exchange once mbedTLS supports it; the unused unencrypted setup mode (protocomm security 0) is no
  longer compiled in.
- `mqtts://` is the documented default; `mqtt://` is documented as unencrypted.
- `tools/install_router.sh` verifies the SHA-256 of every download; `tools/build_firmware.sh`
  refuses to build unless ESP-IDF v5.5.6 is at the pinned commit.
- Releases carry a `SHA256SUMS` file.

**Phase 2, done (2026-12-03):**

- Over-the-air updates: two app slots, SHA-256-checked HTTPS download, automatic rollback.
- Wired setup over the USB cable (`tools/provision.py`) is the default; Bluetooth setup is opt-in.
- TLS-PSK for a broker you run yourself (`ESP_TLS_PSK_VERIFICATION`): the symmetric key protects
  recorded traffic; with ECDHE-PSK the broker keeps forward secrecy too.
- NVS encryption (XTS-AES, HMAC-derived key in eFuse) for settings and Wi-Fi credentials. Flash
  encryption is left off: the firmware holds no secrets, and it would complicate reflashing.

**Still open:**

- If secure boot is ever enabled: RSA-3072, with the spare eFuse key slots kept for revocation,
  the only migration path the boot ROM allows.
- Use a Python build linked against OpenSSL 3.5 or newer for the host tools.

**Phase 3, questions for vendors:**

- Espressif: when do ESP-IDF and mbedTLS 4 / TF-PSA-Crypto gain ML-KEM TLS groups and post-quantum
  secure boot?
- Home Assistant / Mosquitto host: OpenSSL 3.5 or newer with X25519MLKEM768 enabled?
- Router: WPA3-SAE or WPA2-PSK, and current firmware?
- GitHub: hybrid post-quantum TLS on HTTPS (git already negotiates ML-KEM over SSH), and token lifetime policy.
