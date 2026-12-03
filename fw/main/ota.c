#include "ota.h"

#include <string.h>

#include "esp_check.h"
#include "esp_crt_bundle.h"
#include "esp_https_ota.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_partition.h"
#include "mbedtls/sha256.h"

static const char *TAG = "ota";
#define READ_CHUNK 4096

/* SHA-256 of the first `length` bytes written to the update partition. */
static esp_err_t partition_sha256(const esp_partition_t *partition, size_t length, uint8_t out[32])
{
    static uint8_t chunk[READ_CHUNK];
    mbedtls_sha256_context ctx;
    mbedtls_sha256_init(&ctx);
    esp_err_t err = mbedtls_sha256_starts(&ctx, 0) == 0 ? ESP_OK : ESP_FAIL;
    for (size_t offset = 0; err == ESP_OK && offset < length; offset += READ_CHUNK) {
        size_t n = length - offset < READ_CHUNK ? length - offset : READ_CHUNK;
        err = esp_partition_read(partition, offset, chunk, n);
        if (err == ESP_OK && mbedtls_sha256_update(&ctx, chunk, n) != 0) {
            err = ESP_FAIL;
        }
    }
    if (err == ESP_OK && mbedtls_sha256_finish(&ctx, out) != 0) {
        err = ESP_FAIL;
    }
    mbedtls_sha256_free(&ctx);
    return err;
}

esp_err_t ota_apply(const ota_offer_t *offer)
{
    const esp_http_client_config_t http = {
        .url = offer->url,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .timeout_ms = 15000,
        .keep_alive_enable = true,
    };
    const esp_https_ota_config_t config = {.http_config = &http};
    esp_https_ota_handle_t handle = NULL;
    ESP_RETURN_ON_ERROR(esp_https_ota_begin(&config, &handle), TAG, "begin");
    esp_err_t err;
    while ((err = esp_https_ota_perform(handle)) == ESP_ERR_HTTPS_OTA_IN_PROGRESS) {
    }
    if (err != ESP_OK || !esp_https_ota_is_complete_data_received(handle)) {
        ESP_LOGE(TAG, "download failed: %s", esp_err_to_name(err));
        esp_https_ota_abort(handle);
        return err != ESP_OK ? err : ESP_ERR_INVALID_SIZE;
    }
    uint8_t actual[32];
    int length = esp_https_ota_get_image_len_read(handle);
    const esp_partition_t *target = esp_ota_get_next_update_partition(NULL);
    err = length > 0 && target ? partition_sha256(target, (size_t)length, actual) : ESP_FAIL;
    if (err != ESP_OK || memcmp(actual, offer->sha256, sizeof(actual)) != 0) {
        ESP_LOGE(TAG, "image rejected: SHA-256 does not match the offer");
        esp_https_ota_abort(handle);
        return ESP_ERR_INVALID_CRC;
    }
    ESP_RETURN_ON_ERROR(esp_https_ota_finish(handle), TAG, "finish");
    ESP_LOGI(TAG, "update of %d bytes installed; it is kept once it completes a cycle", length);
    return ESP_OK;
}

bool ota_running_image_pending(void)
{
    esp_ota_img_states_t state;
    return esp_ota_get_state_partition(esp_ota_get_running_partition(), &state) == ESP_OK &&
           state == ESP_OTA_IMG_PENDING_VERIFY;
}

void ota_confirm_running_image(void)
{
    esp_ota_img_states_t state;
    if (esp_ota_get_state_partition(esp_ota_get_running_partition(), &state) == ESP_OK &&
        state == ESP_OTA_IMG_PENDING_VERIFY) {
        esp_ota_mark_app_valid_cancel_rollback();
        ESP_LOGI(TAG, "new firmware confirmed");
    }
}
