#include "commissioning.h"
#include "dali.h"
#include "storage.h"
#include "config.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include <string.h>

static const char *TAG = "commissioning";

static SemaphoreHandle_t g_comm_mutex = NULL;

static comm_status_t g_status       = {0};
static uint32_t      g_found_random[DALI_MAX_LAMPS];
static int           g_found_idx    = 0;   
static int           g_current_idx  = 0;  


static bool find_next_device(uint32_t *out_random) {
    uint32_t low  = 0x000000;
    uint32_t high = 0xFFFFFF;

    if (!dali_compare(high)) return false;

    while (low < high) {
        uint32_t mid = low + (high - low) / 2;
        if (dali_compare(mid)) {
            high = mid;
        } else {
            low = mid + 1;
        }

        vTaskDelay(1);
    }

    *out_random = low;
    dali_set_search_addr(low);
    return true;
}


static void scan_task(void *arg) {
    ESP_LOGI(TAG, "Avvio scansione DALI...");

    xSemaphoreTake(g_comm_mutex, portMAX_DELAY);
    g_status.state       = COMM_SCANNING;
    g_status.found_count = 0;
    g_found_idx          = 0;
    xSemaphoreGive(g_comm_mutex);

    dali_bus_lock();
    dali_initialise();
    vTaskDelay(pdMS_TO_TICKS(50));
    dali_randomise();
    vTaskDelay(pdMS_TO_TICKS(100));

    while (true) {
        uint32_t rnd;
        if (!find_next_device(&rnd)) break;  

        ESP_LOGI(TAG, "Dispositivo trovato con random addr 0x%06X", (unsigned)rnd);

        xSemaphoreTake(g_comm_mutex, portMAX_DELAY);
        if (g_found_idx < DALI_MAX_LAMPS) {
            g_found_random[g_found_idx++] = rnd;
            g_status.found_count = g_found_idx;
        }
        xSemaphoreGive(g_comm_mutex);

        dali_withdraw();
        vTaskDelay(pdMS_TO_TICKS(10));

        if (g_found_idx >= DALI_MAX_LAMPS) break;
    }
    dali_bus_unlock();

    ESP_LOGI(TAG, "Scansione completata: %d dispositivo/i non indirizzato/i", g_found_idx);

    xSemaphoreTake(g_comm_mutex, portMAX_DELAY);
    if (g_found_idx == 0) {
        g_status.state     = COMM_DONE;
        g_status.remaining = 0;
    } else {
        g_current_idx            = 0;
        g_status.remaining       = g_found_idx;
        g_status.current_random  = g_found_random[0];
        g_status.state           = COMM_WAITING_USER;
        ESP_LOGI(TAG, "Pronto per l'utente: dispositivo 1/%d (random=0x%06X)",
                 g_found_idx, (unsigned)g_found_random[0]);
    }
    xSemaphoreGive(g_comm_mutex);

    vTaskDelete(NULL);
}


esp_err_t commissioning_start(void) {
    if (g_comm_mutex == NULL) {
        g_comm_mutex = xSemaphoreCreateMutex();
        if (g_comm_mutex == NULL) return ESP_ERR_NO_MEM;
    }

    xSemaphoreTake(g_comm_mutex, portMAX_DELAY);
    memset(&g_status, 0, sizeof(g_status));
    g_status.state = COMM_SCANNING;
    xSemaphoreGive(g_comm_mutex);

    xTaskCreate(scan_task, "comm_scan", 4096, NULL, 5, NULL);
    return ESP_OK;
}

esp_err_t commissioning_assign(uint8_t short_addr, const char *name) {
    if (g_comm_mutex == NULL) return ESP_ERR_INVALID_STATE;

    xSemaphoreTake(g_comm_mutex, portMAX_DELAY);

    if (g_status.state != COMM_WAITING_USER) {
        xSemaphoreGive(g_comm_mutex);
        return ESP_ERR_INVALID_STATE;
    }
    if (short_addr >= DALI_MAX_LAMPS) {
        xSemaphoreGive(g_comm_mutex);
        return ESP_ERR_INVALID_ARG;
    }

    uint32_t current_random = g_status.current_random;
    xSemaphoreGive(g_comm_mutex);

    ESP_LOGI(TAG, "Assegno indirizzo %d al dispositivo (random=0x%06X) nome='%s'",
             short_addr, (unsigned)current_random, name);

    dali_bus_lock();
    dali_initialise();
    vTaskDelay(pdMS_TO_TICKS(20));
    dali_set_search_addr(current_random);
    dali_program_short_addr(short_addr);
    vTaskDelay(pdMS_TO_TICKS(20));
    dali_withdraw();
    dali_bus_unlock();

    lamp_t lamp = {0};
    lamp.addr   = short_addr;
    lamp.active = true;
    lamp.level  = 254;
    strlcpy(lamp.name, name, LAMP_NAME_MAX);
    storage_save_lamp(&lamp);

    xSemaphoreTake(g_comm_mutex, portMAX_DELAY);
    g_current_idx++;
    g_status.remaining--;

    if (g_current_idx >= g_found_idx || g_status.remaining <= 0) {
        dali_terminate();
        g_status.state = COMM_DONE;
        ESP_LOGI(TAG, "Commissioning completato!");
    } else {
        g_status.current_random = g_found_random[g_current_idx];
        g_status.state          = COMM_WAITING_USER;
        ESP_LOGI(TAG, "Prossimo dispositivo: %d/%d (random=0x%06X)",
                 g_current_idx + 1, g_found_idx,
                 (unsigned)g_status.current_random);
    }
    xSemaphoreGive(g_comm_mutex);

    return ESP_OK;
}

esp_err_t commissioning_skip(void) {
    if (g_comm_mutex == NULL) return ESP_ERR_INVALID_STATE;

    xSemaphoreTake(g_comm_mutex, portMAX_DELAY);
    if (g_status.state != COMM_WAITING_USER) {
        xSemaphoreGive(g_comm_mutex);
        return ESP_ERR_INVALID_STATE;
    }
    uint32_t current_random = g_status.current_random;
    xSemaphoreGive(g_comm_mutex);

    dali_bus_lock();
    dali_set_search_addr(current_random);
    dali_withdraw();
    dali_bus_unlock();

    xSemaphoreTake(g_comm_mutex, portMAX_DELAY);
    g_current_idx++;
    g_status.remaining--;

    if (g_current_idx >= g_found_idx || g_status.remaining <= 0) {
        dali_terminate();
        g_status.state = COMM_DONE;
    } else {
        g_status.current_random = g_found_random[g_current_idx];
        g_status.state          = COMM_WAITING_USER;
    }
    xSemaphoreGive(g_comm_mutex);

    return ESP_OK;
}

esp_err_t commissioning_finish(void) {
    dali_terminate();
    if (g_comm_mutex) {
        xSemaphoreTake(g_comm_mutex, portMAX_DELAY);
        g_status.state = COMM_DONE;
        xSemaphoreGive(g_comm_mutex);
    }
    return ESP_OK;
}

void commissioning_get_status(comm_status_t *out) {
    if (g_comm_mutex) xSemaphoreTake(g_comm_mutex, portMAX_DELAY);
    memcpy(out, &g_status, sizeof(comm_status_t));
    if (g_comm_mutex) xSemaphoreGive(g_comm_mutex);
}