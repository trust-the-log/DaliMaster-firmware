#include "ota.h"
#include "esp_ota_ops.h"
#include "esp_log.h"
#include <string.h>

static const char *TAG = "ota";

static esp_ota_handle_t        s_handle   = 0;
static const esp_partition_t  *s_part     = NULL;
static uint32_t                s_total    = 0;
static uint32_t                s_received = 0;
static bool                    s_active   = false;

esp_err_t ota_begin(uint32_t total_size)
{
    if (s_active) ota_abort();
    s_part = esp_ota_get_next_update_partition(NULL);
    if (!s_part) { ESP_LOGE(TAG, "Nessuna partizione OTA disponibile"); return ESP_FAIL; }

    esp_err_t err = esp_ota_begin(s_part, total_size ? total_size : OTA_SIZE_UNKNOWN, &s_handle);
    if (err != ESP_OK) { ESP_LOGE(TAG, "esp_ota_begin: %s", esp_err_to_name(err)); return err; }

    s_total    = total_size;
    s_received = 0;
    s_active   = true;
    ESP_LOGI(TAG, "OTA begin su '%s' (%u byte attesi)", s_part->label, (unsigned)total_size);
    return ESP_OK;
}

esp_err_t ota_write(const uint8_t *data, size_t len)
{
    if (!s_active) return ESP_ERR_INVALID_STATE;
    esp_err_t err = esp_ota_write(s_handle, data, len);
    if (err != ESP_OK) { ESP_LOGE(TAG, "esp_ota_write: %s", esp_err_to_name(err)); ota_abort(); return err; }
    s_received += len;
    return ESP_OK;
}

esp_err_t ota_end(void)
{
    if (!s_active) return ESP_ERR_INVALID_STATE;
    esp_err_t err = esp_ota_end(s_handle);
    s_active = false;
    if (err != ESP_OK) { ESP_LOGE(TAG, "esp_ota_end: %s", esp_err_to_name(err)); return err; }
    err = esp_ota_set_boot_partition(s_part);
    if (err != ESP_OK) { ESP_LOGE(TAG, "set_boot: %s", esp_err_to_name(err)); return err; }
    ESP_LOGI(TAG, "OTA completata (%u byte). Reboot imminente.", (unsigned)s_received);
    return ESP_OK;
}

void ota_abort(void)
{
    if (s_active) { esp_ota_abort(s_handle); s_active = false; }
    s_received = 0;
}

uint32_t ota_received(void) { return s_received; }
