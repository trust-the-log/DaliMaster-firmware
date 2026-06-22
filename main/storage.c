#include "storage.h"
#include "nvs_flash.h"
#include "nvs.h"
#include "esp_log.h"
#include <string.h>

static const char *TAG = "storage";

esp_err_t storage_init(void) {
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_LOGW(TAG, "Partizione NVS corrotta — cancellazione e reinizializzazione");
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    return err;
}

esp_err_t storage_save_wifi(const wifi_cfg_t *cfg) {
    nvs_handle_t h;
    esp_err_t err = nvs_open(NVS_WIFI_NS, NVS_READWRITE, &h);
    if (err != ESP_OK) return err;

    err = nvs_set_str(h, "ssid", cfg->ssid);
    if (err == ESP_OK) err = nvs_set_str(h, "pass", cfg->password);
    if (err == ESP_OK) err = nvs_set_u8(h, "configured", cfg->configured ? 1 : 0);
    if (err == ESP_OK) err = nvs_commit(h);

    nvs_close(h);
    return err;
}

esp_err_t storage_load_wifi(wifi_cfg_t *cfg) {
    memset(cfg, 0, sizeof(*cfg));

    nvs_handle_t h;
    esp_err_t err = nvs_open(NVS_WIFI_NS, NVS_READONLY, &h);
    if (err != ESP_OK) {
        cfg->configured = false;
        return err;
    }
    size_t len = sizeof(cfg->ssid);
    err = nvs_get_str(h, "ssid", cfg->ssid, &len);
    if (err != ESP_OK && err != ESP_ERR_NVS_NOT_FOUND)
        ESP_LOGW(TAG, "Errore lettura ssid: %s", esp_err_to_name(err));

    len = sizeof(cfg->password);
    err = nvs_get_str(h, "pass", cfg->password, &len);
    if (err != ESP_OK && err != ESP_ERR_NVS_NOT_FOUND)
        ESP_LOGW(TAG, "Errore lettura password: %s", esp_err_to_name(err));

    uint8_t c = 0;
    nvs_get_u8(h, "configured", &c);
    cfg->configured = (c == 1);
    nvs_close(h);
    return ESP_OK;
}

esp_err_t storage_save_ap(const ap_cfg_t *cfg) {
    nvs_handle_t h;
    esp_err_t err = nvs_open(NVS_WIFI_NS, NVS_READWRITE, &h);
    if (err != ESP_OK) return err;

    err = nvs_set_str(h, "ap_ssid", cfg->ssid);
    if (err == ESP_OK) err = nvs_set_str(h, "ap_pass", cfg->password);
    if (err == ESP_OK) err = nvs_set_str(h, "ap_ip",   cfg->ip);
    if (err == ESP_OK) err = nvs_set_u8 (h, "ap_cfgd",  cfg->configured ? 1 : 0);
    if (err == ESP_OK) err = nvs_commit(h);

    nvs_close(h);
    return err;
}

esp_err_t storage_load_ap(ap_cfg_t *cfg) {
    memset(cfg, 0, sizeof(*cfg));

    nvs_handle_t h;
    esp_err_t err = nvs_open(NVS_WIFI_NS, NVS_READONLY, &h);
    if (err != ESP_OK) {
        cfg->configured = false;
        return err;
    }
    size_t len = sizeof(cfg->ssid);
    err = nvs_get_str(h, "ap_ssid", cfg->ssid, &len);
    if (err != ESP_OK && err != ESP_ERR_NVS_NOT_FOUND)
        ESP_LOGW(TAG, "Errore lettura ap_ssid: %s", esp_err_to_name(err));

    len = sizeof(cfg->password);
    err = nvs_get_str(h, "ap_pass", cfg->password, &len);
    if (err != ESP_OK && err != ESP_ERR_NVS_NOT_FOUND)
        ESP_LOGW(TAG, "Errore lettura ap_pass: %s", esp_err_to_name(err));

    len = sizeof(cfg->ip);
    err = nvs_get_str(h, "ap_ip", cfg->ip, &len);
    if (err != ESP_OK && err != ESP_ERR_NVS_NOT_FOUND)
        ESP_LOGW(TAG, "Errore lettura ap_ip: %s", esp_err_to_name(err));

    uint8_t c = 0;
    nvs_get_u8(h, "ap_cfgd", &c);
    cfg->configured = (c == 1);
    nvs_close(h);
    return ESP_OK;
}

esp_err_t storage_save_lamp(const lamp_t *lamp) {
    if (lamp->addr >= DALI_MAX_LAMPS) return ESP_ERR_INVALID_ARG;

    nvs_handle_t h;
    char key[16];
    snprintf(key, sizeof(key), "lamp_%d", lamp->addr);
    esp_err_t err = nvs_open(NVS_DALI_NS, NVS_READWRITE, &h);
    if (err != ESP_OK) return err;
    err = nvs_set_blob(h, key, lamp, sizeof(lamp_t));
    if (err == ESP_OK) err = nvs_commit(h);
    nvs_close(h);
    return err;
}

esp_err_t storage_load_lamp(uint8_t addr, lamp_t *out) {
    if (addr >= DALI_MAX_LAMPS) return ESP_ERR_INVALID_ARG;
    memset(out, 0, sizeof(*out));

    nvs_handle_t h;
    esp_err_t err = nvs_open(NVS_DALI_NS, NVS_READONLY, &h);
    if (err != ESP_OK) return err;

    char key[16];
    snprintf(key, sizeof(key), "lamp_%d", addr);
    size_t sz = sizeof(lamp_t);
    err = nvs_get_blob(h, key, out, &sz);
    nvs_close(h);
    return err;
}

esp_err_t storage_load_lamps(lamp_t lamps[DALI_MAX_LAMPS]) {
    nvs_handle_t h;
    memset(lamps, 0, sizeof(lamp_t) * DALI_MAX_LAMPS);
    esp_err_t err = nvs_open(NVS_DALI_NS, NVS_READONLY, &h);
    if (err != ESP_OK) {
        // Namespace ancora inesistente = nessuna lampada: non è un errore fatale
        return (err == ESP_ERR_NVS_NOT_FOUND) ? ESP_OK : err;
    }

    for (int i = 0; i < DALI_MAX_LAMPS; i++) {
        char key[16];
        snprintf(key, sizeof(key), "lamp_%d", i);
        size_t sz = sizeof(lamp_t);
        esp_err_t e = nvs_get_blob(h, key, &lamps[i], &sz);
        if (e != ESP_OK && e != ESP_ERR_NVS_NOT_FOUND)
            ESP_LOGW(TAG, "Errore lettura %s: %s", key, esp_err_to_name(e));
    }
    nvs_close(h);
    return ESP_OK;
}

esp_err_t storage_clear_lamps(void) {
    nvs_handle_t h;
    esp_err_t err = nvs_open(NVS_DALI_NS, NVS_READWRITE, &h);
    if (err != ESP_OK) return err;
    err = nvs_erase_all(h);
    if (err == ESP_OK) err = nvs_commit(h);
    nvs_close(h);
    return err;
}
