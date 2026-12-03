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
| Wi-Fi setup over Bluetooth | `fw/main/provisioning.c` (`wifi_prov_mgr_start_provisioning`) | ESP-IDF protocomm security 1: X25519 ECDH, SHA-256 of the setup PIN, AES-256-CTR | P0 | Carries long-lived Wi-Fi credentials; the PIN gives no protection once X25519 is broken |
| Setup PIN | `fw/main/settings.c` (`settings_provisioning_pin`) | hardware RNG, 8 digits | none | Random per device; about 2 % modulo bias, irrelevant for a 5-minute window |
| MQTT client TLS | `fw/main/net_wifi.c` (`esp_mqtt_client_config_t`) | mbedTLS 3.6.7, TLS 1.3 and 1.2, ECDHE with RSA/ECDSA certificates, full public CA bundle | P2 data, P1 agility | No PQ key exchange in this mbedTLS |
| Plaintext MQTT option | `fw/main/settings.c` (`settings_save_mqtt_uri`) | `mqtt://` accepted | classical gap | Sends the broker password unencrypted; documented as such, `mqtts://` recommended |
| Bluetooth broadcast | `fw/components/airpuck_core/src/bthome.c` | none (BTHome v2 unencrypted by design) | none | Public sensor readings |
| Bluetooth pairing | `fw/sdkconfig` (`BT_NIMBLE_SM_SC`) | ECDH P-256 | none | Compiled in but unused: advertising is non-connectable |
| Wi-Fi link | `fw/sdkconfig` (`ESP_WIFI_ENABLE_WPA3_SAE`) | WPA2-PSK (symmetric) or WPA3-SAE (elliptic curve) | P2 | Depends on the router |
| Stored credentials | NVS (`mqtt_uri`, `prov_pin`, Wi-Fi store) | plaintext; NVS and flash encryption off | classical gap | Physical-access risk, not post-quantum |
| Firmware integrity | `fw/sdkconfig` (`SECURE_BOOT` off), `fw/partitions.csv` (no OTA) | none | decision pending | The ESP32-C6 boot ROM supports only RSA-3072 or ECDSA secure boot; eFuse key digests are permanent |
| Host downloads | `tools/jlc.py`, `tools/fetch_libs.py` | Python with OpenSSL 3.0.15 | P2 | No X25519MLKEM768 (needs OpenSSL 3.5+); public data only |
| Toolchain downloads | `tools/install_router.sh`, `tools/build_firmware.sh` | curl/git with LibreSSL; SHA-256 pinned | P2 | Downloads are checked against pinned SHA-256 digests and an ESP-IDF commit hash |
| git / GitHub | SSH remote (`ssh.github.com:443`), Ed25519 user key | OpenSSH 10.6, key exchange mlkem768x25519-sha256 (verified 2026-12-03) | none (transport) | Hybrid post-quantum key exchange protects recorded sessions; the Ed25519 authentication key is classical but only matters live. The `gh` CLI still uses HTTPS with an OAuth token |
| CI | `.github/workflows/host-tests.yml` | read-only token, no secrets | none | `actions/checkout` pinned by tag, not commit |
| Releases | GitHub releases | `SHA256SUMS` attached | none | Hash-based integrity check for every release file |

## Risk tiers

- **Fix now (broken classical crypto):** no findings in project code.
- **P0 (harvest now, decrypt later; long-lived roots):** Wi-Fi setup over Bluetooth. Also a
  decision for the future: a secure-boot key, once burned, cannot be changed to a post-quantum one
  on this chip.
- **P1 (crypto-agility blockers):** no over-the-air updates; no ML-KEM in mbedTLS 3.6.7. No buffer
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

**Phase 2, agility and long-lived roots (not started):**

- Over-the-air updates (two app partitions with rollback), so crypto fixes do not need USB.
- A wired setup path: Wi-Fi credentials over the USB serial console, which removes the P0 radio
  exposure.
- TLS-PSK for a broker you run yourself (`ESP_TLS_PSK_VERIFICATION`): symmetric only, so nothing
  to harvest, at the cost of forward secrecy.
- NVS and flash encryption (AES, symmetric) for stored credentials.
- If secure boot is ever enabled: RSA-3072, with the spare eFuse key slots kept for revocation,
  the only migration path the boot ROM allows.
- Use a Python build linked against OpenSSL 3.5 or newer for the host tools.

**Phase 3, questions for vendors:**

- Espressif: when do ESP-IDF and mbedTLS 4 / TF-PSA-Crypto gain ML-KEM TLS groups and post-quantum
  secure boot?
- Home Assistant / Mosquitto host: OpenSSL 3.5 or newer with X25519MLKEM768 enabled?
- Router: WPA3-SAE or WPA2-PSK, and current firmware?
- GitHub: hybrid post-quantum TLS on HTTPS (git already negotiates ML-KEM over SSH), and token lifetime policy.
