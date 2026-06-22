#include "config.h"
#include "dali.h"
#include "storage.h"
#include "wifi_manager.h"
#include "app_link.h"
#include "link_cdc.h"
#include "link_tcp.h"
#include "http_ota.h"
#include "esp_log.h"
#include "nvs_flash.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "main";

void app_main(void)
{
    ESP_LOGI(TAG, "%s v%s — avvio", FW_NAME, FW_VERSION);

    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ESP_ERROR_CHECK(nvs_flash_init());
    }

    ESP_ERROR_CHECK(storage_init());
    ESP_ERROR_CHECK(dali_init());
    ESP_ERROR_CHECK(wifi_manager_init());
    ESP_ERROR_CHECK(app_link_init());
    ESP_ERROR_CHECK(link_cdc_init());
    ESP_ERROR_CHECK(link_tcp_init());
    ESP_ERROR_CHECK(http_ota_init());

    char ip[16] = {0};
    wifi_manager_get_ip(ip, sizeof(ip));
    ESP_LOGI(TAG, "Pronto. AP='%s'  IP=%s  TCP:%d  +USB-CDC  +Web System http://%s/",
             wifi_manager_ap_ssid(), ip, APP_LINK_TCP_PORT, ip);
}
