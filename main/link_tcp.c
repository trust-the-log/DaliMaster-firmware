#include "link_tcp.h"
#include "app_link.h"
#include "config.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lwip/sockets.h"
#include <string.h>

static const char *TAG = "link_tcp";

static void tcp_write(void *ctx, const uint8_t *data, size_t len)
{
    int sock = (int)(intptr_t)ctx;
    size_t off = 0;
    while (off < len) {
        int w = send(sock, data + off, len - off, 0);
        if (w <= 0) break;
        off += (size_t)w;
    }
}

static void tcp_client_task(void *arg)
{
    int sock = (int)(intptr_t)arg;
    struct timeval tv = { .tv_sec = 0, .tv_usec = 500000 };
    setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));

    app_session_t *s = app_link_open(tcp_write, (void *)(intptr_t)sock);
    if (!s) { close(sock); vTaskDelete(NULL); return; }

    uint8_t buf[512];
    while (1) {
        int n = recv(sock, buf, sizeof(buf), 0);
        if (n <= 0) break;
        app_link_feed(s, buf, (size_t)n);
    }
    app_link_close(s);
    close(sock);
    ESP_LOGI(TAG, "client TCP disconnesso");
    vTaskDelete(NULL);
}

static void tcp_server_task(void *arg)
{
    (void)arg;
    int ls = socket(AF_INET, SOCK_STREAM, 0);
    if (ls < 0) { ESP_LOGE(TAG, "socket fallita"); vTaskDelete(NULL); return; }
    int opt = 1; setsockopt(ls, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    struct sockaddr_in addr = {0};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(APP_LINK_TCP_PORT);

    if (bind(ls, (struct sockaddr *)&addr, sizeof(addr)) != 0) { ESP_LOGE(TAG, "bind :%d fallita", APP_LINK_TCP_PORT); close(ls); vTaskDelete(NULL); return; }
    if (listen(ls, 4) != 0) { ESP_LOGE(TAG, "listen fallita"); close(ls); vTaskDelete(NULL); return; }
    ESP_LOGI(TAG, "in ascolto su TCP :%d", APP_LINK_TCP_PORT);

    while (1) {
        struct sockaddr_in cli; socklen_t cl = sizeof(cli);
        int cs = accept(ls, (struct sockaddr *)&cli, &cl);
        if (cs < 0) { vTaskDelay(pdMS_TO_TICKS(100)); continue; }
        if (xTaskCreate(tcp_client_task, "tcp_cli", 4096, (void *)(intptr_t)cs, 5, NULL) != pdPASS) {
            close(cs);
        }
    }
}

esp_err_t link_tcp_init(void)
{
    return xTaskCreate(tcp_server_task, "tcp_srv", 4096, NULL, 5, NULL) == pdPASS ? ESP_OK : ESP_FAIL;
}
