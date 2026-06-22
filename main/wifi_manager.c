#include "wifi_manager.h"
#include "config.h"
#include "storage.h"
#include "esp_log.h"
#include "esp_wifi.h"
#include "esp_netif.h"
#include "esp_event.h"
#include "esp_mac.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/task.h"
#include <string.h>

static const char *TAG = "wifi_manager";

#define STA_CONNECTED_BIT   BIT0
#define STA_FAIL_BIT        BIT1

static EventGroupHandle_t s_wifi_event_group = NULL;
static volatile bool      s_sta_connected    = false;
static volatile bool      s_reconfiguring    = false;
static int                s_retry_count      = 0;

static esp_netif_t *s_netif_ap  = NULL;
static esp_netif_t *s_netif_sta = NULL;


static void wifi_event_handler(void *arg, esp_event_base_t event_base,
                               int32_t event_id, void *event_data)
{
    if (event_base == WIFI_EVENT) {
        switch (event_id) {
            case WIFI_EVENT_STA_START:
                esp_wifi_connect();
                break;

            case WIFI_EVENT_STA_DISCONNECTED:
                s_sta_connected = false;
                if (s_reconfiguring) break;
                if (s_retry_count < WIFI_MAX_RETRY) {
                    s_retry_count++;
                    ESP_LOGW(TAG, "STA disconnessa, tentativo %d/%d",
                             s_retry_count, WIFI_MAX_RETRY);
                    esp_wifi_connect();
                } else {
                    ESP_LOGE(TAG, "Impossibile connettersi alla rete WiFi");
                    if (s_wifi_event_group)
                        xEventGroupSetBits(s_wifi_event_group, STA_FAIL_BIT);
                }
                break;

            case WIFI_EVENT_AP_STACONNECTED: {
                wifi_event_ap_staconnected_t *e = event_data;
                ESP_LOGI(TAG, "Client connesso all'AP — MAC " MACSTR, MAC2STR(e->mac));
                break;
            }
            case WIFI_EVENT_AP_STADISCONNECTED: {
                wifi_event_ap_stadisconnected_t *e = event_data;
                ESP_LOGI(TAG, "Client disconnesso dall'AP — MAC " MACSTR, MAC2STR(e->mac));
                break;
            }
            default:
                break;
        }
    } else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t *e = event_data;
        ESP_LOGI(TAG, "STA IP: " IPSTR, IP2STR(&e->ip_info.ip));
        s_retry_count   = 0;
        s_sta_connected = true;
        if (s_wifi_event_group)
            xEventGroupSetBits(s_wifi_event_group, STA_CONNECTED_BIT);
    }
}


static char s_ap_ssid[32] = WIFI_AP_SSID;   

static void fill_ap_config(wifi_config_t *cfg)
{
    ap_cfg_t saved;
    bool has_custom = (storage_load_ap(&saved) == ESP_OK &&
                       saved.configured && strlen(saved.ssid) > 0);

    const char *ssid = has_custom ? saved.ssid     : WIFI_AP_SSID;
    const char *pass = has_custom ? saved.password : WIFI_AP_PASS;

    memset(cfg, 0, sizeof(*cfg));
    strlcpy((char *)cfg->ap.ssid,     ssid, sizeof(cfg->ap.ssid));
    strlcpy((char *)cfg->ap.password, pass, sizeof(cfg->ap.password));
    cfg->ap.ssid_len       = strlen(ssid);
    cfg->ap.channel        = WIFI_AP_CHANNEL;
    cfg->ap.max_connection = 4;
    cfg->ap.authmode       = (strlen(pass) >= 8) ? WIFI_AUTH_WPA2_PSK
                                                 : WIFI_AUTH_OPEN;

    strlcpy(s_ap_ssid, ssid, sizeof(s_ap_ssid));
}

static void apply_ap_static_ip(esp_netif_t *netif_ap)
{
    ap_cfg_t saved;
    if (storage_load_ap(&saved) != ESP_OK || !saved.configured || strlen(saved.ip) == 0)
        return;

    esp_netif_ip_info_t info;
    if (esp_netif_str_to_ip4(saved.ip, &info.ip) != ESP_OK) {
        ESP_LOGW(TAG, "IP AP salvato non valido ('%s'), uso il default", saved.ip);
        return;
    }
    info.gw = info.ip;                             
    info.netmask.addr = ESP_IP4TOADDR(255, 255, 255, 0);

    esp_netif_dhcps_stop(netif_ap);
    esp_err_t err = esp_netif_set_ip_info(netif_ap, &info);
    esp_netif_dhcps_start(netif_ap);

    if (err == ESP_OK) ESP_LOGI(TAG, "IP AP custom applicato: %s", saved.ip);
    else                ESP_LOGW(TAG, "Impossibile applicare IP AP custom: %s", esp_err_to_name(err));
}

// ── Init ──────────────────────────────────────────────────────────────────────

esp_err_t wifi_manager_init(void)
{
    s_wifi_event_group = xEventGroupCreate();
    if (!s_wifi_event_group) return ESP_ERR_NO_MEM;

    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    s_netif_ap  = esp_netif_create_default_wifi_ap();
    s_netif_sta = esp_netif_create_default_wifi_sta();

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));

    ESP_ERROR_CHECK(esp_event_handler_instance_register(
        WIFI_EVENT, ESP_EVENT_ANY_ID, wifi_event_handler, NULL, NULL));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(
        IP_EVENT, IP_EVENT_STA_GOT_IP, wifi_event_handler, NULL, NULL));

    wifi_config_t ap_cfg;
    fill_ap_config(&ap_cfg);
    apply_ap_static_ip(s_netif_ap);

    wifi_cfg_t saved;
    bool has_sta = (storage_load_wifi(&saved) == ESP_OK &&
                    saved.configured && strlen(saved.ssid) > 0);

    if (has_sta) {
        wifi_config_t sta_cfg = {0};
        strlcpy((char *)sta_cfg.sta.ssid,     saved.ssid,     sizeof(sta_cfg.sta.ssid));
        strlcpy((char *)sta_cfg.sta.password, saved.password, sizeof(sta_cfg.sta.password));
        sta_cfg.sta.threshold.authmode = WIFI_AUTH_WPA2_PSK;

        ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_APSTA));
        ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP,  &ap_cfg));
        ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &sta_cfg));
        ESP_LOGI(TAG, "Modalità APSTA — AP: %s, STA: %s", s_ap_ssid, saved.ssid);
    } else {
        ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_AP));
        ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &ap_cfg));
        ESP_LOGI(TAG, "Modalità AP — SSID: %s", s_ap_ssid);
    }

    ESP_ERROR_CHECK(esp_wifi_start());

    if (has_sta) {
        EventBits_t bits = xEventGroupWaitBits(s_wifi_event_group,
                                               STA_CONNECTED_BIT | STA_FAIL_BIT,
                                               pdFALSE, pdFALSE,
                                               pdMS_TO_TICKS(10000));
        if (bits & STA_CONNECTED_BIT)
            ESP_LOGI(TAG, "STA connessa con successo");
        else
            ESP_LOGW(TAG, "STA non connessa — l'AP resta comunque attivo");
    }

    return ESP_OK;
}

// ── Connessione STA dinamica ──────────────────────────────────────────────────

esp_err_t wifi_manager_connect_sta(const char *ssid, const char *password)
{
    if (!ssid || strlen(ssid) == 0) return ESP_ERR_INVALID_ARG;

    wifi_config_t sta_cfg = {0};
    strlcpy((char *)sta_cfg.sta.ssid,     ssid,                  sizeof(sta_cfg.sta.ssid));
    strlcpy((char *)sta_cfg.sta.password, password ? password : "", sizeof(sta_cfg.sta.password));
    sta_cfg.sta.threshold.authmode = WIFI_AUTH_WPA2_PSK;

    s_retry_count   = 0;
    s_sta_connected = false;
    s_reconfiguring = true; 
    xEventGroupClearBits(s_wifi_event_group, STA_CONNECTED_BIT | STA_FAIL_BIT);

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_APSTA));
    esp_wifi_disconnect();   
    vTaskDelay(pdMS_TO_TICKS(100));   
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &sta_cfg));

    s_reconfiguring = false;
    ESP_ERROR_CHECK(esp_wifi_connect());

    ESP_LOGI(TAG, "Connessione a '%s' in corso...", ssid);

    EventBits_t bits = xEventGroupWaitBits(s_wifi_event_group,
                                           STA_CONNECTED_BIT | STA_FAIL_BIT,
                                           pdFALSE, pdFALSE,
                                           pdMS_TO_TICKS(15000));
    return (bits & STA_CONNECTED_BIT) ? ESP_OK : ESP_FAIL;
}

bool wifi_manager_is_sta_connected(void)
{
    return s_sta_connected;
}

esp_err_t wifi_manager_get_ip(char *buf, size_t len)
{
    if (s_sta_connected && s_netif_sta) {
        esp_netif_ip_info_t info;
        if (esp_netif_get_ip_info(s_netif_sta, &info) == ESP_OK) {
            snprintf(buf, len, IPSTR, IP2STR(&info.ip));
            return ESP_OK;
        }
    }
    if (s_netif_ap) {
        esp_netif_ip_info_t info;
        if (esp_netif_get_ip_info(s_netif_ap, &info) == ESP_OK) {
            snprintf(buf, len, IPSTR, IP2STR(&info.ip));
            return ESP_OK;
        }
    }
    strlcpy(buf, "0.0.0.0", len);
    return ESP_FAIL;
}

const char *wifi_manager_ap_ssid(void)
{
    return s_ap_ssid;
}
