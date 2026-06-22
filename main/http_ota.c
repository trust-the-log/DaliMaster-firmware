#include "http_ota.h"
#include "ota.h"
#include "config.h"
#include "wifi_manager.h"
#include "esp_http_server.h"
#include "esp_system.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <string.h>

static const char *TAG = "http_ota";
static httpd_handle_t s_server = NULL;

static const char HTML_HEAD[] =
"<!DOCTYPE html><html lang='it'><head><meta charset='utf-8'>"
"<meta name='viewport' content='width=device-width,initial-scale=1'>"
"<title>DaliMaster &middot; System</title><style>"
"body{font-family:Segoe UI,system-ui,sans-serif;background:#1b1b1f;color:#e6e6e6;margin:0;padding:24px}"
".card{max-width:560px;margin:0 auto;background:#26262b;border:1px solid #3a3a40;border-radius:10px;padding:20px}"
"h1{font-size:20px;margin:0 0 4px}.muted{color:#9a9aa2;font-size:13px;margin-bottom:18px}"
"table{width:100%;border-collapse:collapse;margin-bottom:18px;font-size:14px}"
"td{padding:4px 0;border-bottom:1px solid #34343a}td:last-child{text-align:right;color:#bdbdc6}"
"input[type=file]{width:100%;margin:8px 0}button{background:#3b82f6;color:#fff;border:0;border-radius:6px;"
"padding:9px 16px;font-size:14px;cursor:pointer;margin-right:8px}button.sec{background:#3a3a40}"
"progress{width:100%;height:14px;margin:12px 0}#s{font-size:13px;color:#9a9aa2;min-height:18px}"
"</style></head><body><div class='card'><h1>";

static const char HTML_A[] =
"</h1><div class='muted'>Pagina di sistema &middot; aggiornamento firmware</div>"
"<table><tr><td>Versione firmware</td><td>v";

static const char HTML_B[] =
"</td></tr><tr><td>Indirizzo IP</td><td>";

static const char HTML_C[] =
"</td></tr><tr><td>Access Point</td><td>";

static const char HTML_TAIL[] =
"</td></tr></table>"
"<input type='file' id='f' accept='.bin'>"
"<div><button onclick='up()'>Aggiorna firmware</button>"
"<button class='sec' onclick='rb()'>Riavvia</button></div>"
"<progress id='p' max='100' value='0'></progress><div id='s'></div>"
"<script>"
"function up(){var f=document.getElementById('f').files[0];if(!f){msg('Seleziona un file .bin');return;}"
"var x=new XMLHttpRequest();x.open('POST','/update');"
"x.upload.onprogress=function(e){if(e.lengthComputable)document.getElementById('p').value=e.loaded/e.total*100;};"
"x.onload=function(){msg(x.status==200?'Aggiornamento completato. Riavvio in corso...':'Errore: '+x.responseText);};"
"x.onerror=function(){msg('Errore di rete durante l\\'upload');};"
"msg('Caricamento...');x.send(f);}"
"function rb(){fetch('/reboot',{method:'POST'});msg('Riavvio inviato...');}"
"function msg(t){document.getElementById('s').innerText=t;}"
"</script></div></body></html>";

static void reboot_task(void *arg) { (void)arg; vTaskDelay(pdMS_TO_TICKS(800)); esp_restart(); }

static esp_err_t index_get(httpd_req_t *req)
{
    char ip[16] = {0};
    wifi_manager_get_ip(ip, sizeof(ip));
    const char *ap = wifi_manager_ap_ssid();

    httpd_resp_set_type(req, "text/html");
    httpd_resp_sendstr_chunk(req, HTML_HEAD);
    httpd_resp_sendstr_chunk(req, FW_NAME);
    httpd_resp_sendstr_chunk(req, HTML_A);
    httpd_resp_sendstr_chunk(req, FW_VERSION);
    httpd_resp_sendstr_chunk(req, HTML_B);
    httpd_resp_sendstr_chunk(req, ip[0] ? ip : "n/d");
    httpd_resp_sendstr_chunk(req, HTML_C);
    httpd_resp_sendstr_chunk(req, ap);
    httpd_resp_sendstr_chunk(req, HTML_TAIL);
    httpd_resp_sendstr_chunk(req, NULL);   // fine
    return ESP_OK;
}

static esp_err_t update_post(httpd_req_t *req)
{
    int total = req->content_len;
    ESP_LOGI(TAG, "Upload firmware: %d byte", total);

    if (ota_begin(total > 0 ? (uint32_t)total : 0) != ESP_OK) {
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "ota begin");
        return ESP_FAIL;
    }

    char buf[1024];
    int remaining = total;
    while (remaining > 0) {
        int want = remaining < (int)sizeof(buf) ? remaining : (int)sizeof(buf);
        int r = httpd_req_recv(req, buf, want);
        if (r <= 0) {
            if (r == HTTPD_SOCK_ERR_TIMEOUT) continue;
            ota_abort();
            httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "recv");
            return ESP_FAIL;
        }
        if (ota_write((const uint8_t *)buf, r) != ESP_OK) {
            ota_abort();
            httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "ota write");
            return ESP_FAIL;
        }
        remaining -= r;
    }

    if (ota_end() != ESP_OK) {
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "ota end");
        return ESP_FAIL;
    }

    httpd_resp_sendstr(req, "OK");
    xTaskCreate(reboot_task, "reboot", 2048, NULL, 5, NULL);
    return ESP_OK;
}

static esp_err_t reboot_post(httpd_req_t *req)
{
    httpd_resp_sendstr(req, "OK");
    xTaskCreate(reboot_task, "reboot", 2048, NULL, 5, NULL);
    return ESP_OK;
}

esp_err_t http_ota_init(void)
{
    httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
    cfg.lru_purge_enable = true;
    cfg.stack_size = 6144;
    cfg.max_uri_handlers = 8;

    esp_err_t err = httpd_start(&s_server, &cfg);
    if (err != ESP_OK) { ESP_LOGE(TAG, "httpd_start: %s", esp_err_to_name(err)); return err; }

    httpd_uri_t index  = { .uri = "/",       .method = HTTP_GET,  .handler = index_get  };
    httpd_uri_t update = { .uri = "/update", .method = HTTP_POST, .handler = update_post };
    httpd_uri_t reboot = { .uri = "/reboot", .method = HTTP_POST, .handler = reboot_post };
    httpd_register_uri_handler(s_server, &index);
    httpd_register_uri_handler(s_server, &update);
    httpd_register_uri_handler(s_server, &reboot);

    ESP_LOGI(TAG, "Pagina System/OTA su http://<ip>/  (porta 80)");
    return ESP_OK;
}
