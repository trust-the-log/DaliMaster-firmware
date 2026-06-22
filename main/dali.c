#include "dali.h"
#include "config.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "esp_attr.h"
#include "esp_cpu.h"
#include "esp_rom_sys.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include <string.h>

static const char *TAG = "dali";
static SemaphoreHandle_t dali_mutex     = NULL; 
static SemaphoreHandle_t dali_bus_mutex = NULL; 

// ── Monitor trace-hook ────────────────────────────────────────────────────────
static dali_trace_cb_t s_trace_cb   = NULL;
static void           *s_trace_user = NULL;
void dali_set_trace_cb(dali_trace_cb_t cb, void *user) { s_trace_cb = cb; s_trace_user = user; }
static inline void trace_frame(uint8_t dir, const uint8_t *b, uint8_t n) {
    if (s_trace_cb) s_trace_cb(dir, b, n, s_trace_user);
}

static portMUX_TYPE dali_spinlock = portMUX_INITIALIZER_UNLOCKED;


static inline void IRAM_ATTR line_high(void) {  
    gpio_set_level(DALI_TX_GPIO, DALI_TX_ACTIVE_LOW ? 0 : 1);
}
static inline void IRAM_ATTR line_low(void) { 
    gpio_set_level(DALI_TX_GPIO, DALI_TX_ACTIVE_LOW ? 1 : 0);
}
static inline int IRAM_ATTR rx_read(void) {
    int v = gpio_get_level(DALI_RX_GPIO);
    return DALI_RX_ACTIVE_LOW ? !v : v;
}

static inline void IRAM_ATTR delay_us(uint32_t us) {
    uint32_t start = esp_cpu_get_cycle_count();
    uint32_t cycles = us * (esp_rom_get_cpu_ticks_per_us());
    while ((esp_cpu_get_cycle_count() - start) < cycles) { /* busy-wait */ }
}

// ── Init ──────────────────────────────────────────────────────────────────────

esp_err_t dali_init(void) {
    gpio_config_t tx_cfg = {
        .pin_bit_mask = (1ULL << DALI_TX_GPIO),
        .mode         = GPIO_MODE_OUTPUT,
        .pull_up_en   = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type    = GPIO_INTR_DISABLE,
    };
    gpio_config(&tx_cfg);
    line_high(); // idle = high

    gpio_config_t rx_cfg = {
        .pin_bit_mask = (1ULL << DALI_RX_GPIO),
        .mode         = GPIO_MODE_INPUT,
        .pull_up_en   = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type    = GPIO_INTR_DISABLE,
    };
    gpio_config(&rx_cfg);

    dali_mutex = xSemaphoreCreateMutex();
    if (dali_mutex == NULL) return ESP_ERR_NO_MEM;

    dali_bus_mutex = xSemaphoreCreateRecursiveMutex();
    if (dali_bus_mutex == NULL) return ESP_ERR_NO_MEM;

    ESP_LOGI(TAG, "DALI init OK — TX=GPIO%d RX=GPIO%d (TX_inv=%d RX_inv=%d)",
             DALI_TX_GPIO, DALI_RX_GPIO, DALI_TX_ACTIVE_LOW, DALI_RX_ACTIVE_LOW);
    return ESP_OK;
}

void dali_bus_lock(void)   { if (dali_bus_mutex) xSemaphoreTakeRecursive(dali_bus_mutex, portMAX_DELAY); }
void dali_bus_unlock(void) { if (dali_bus_mutex) xSemaphoreGiveRecursive(dali_bus_mutex); }


static void IRAM_ATTR send_bit(int bit) {
    if (bit) {
        line_low();  delay_us(DALI_HALF_BIT_US);
        line_high(); delay_us(DALI_HALF_BIT_US);
    } else {
        line_high(); delay_us(DALI_HALF_BIT_US);
        line_low();  delay_us(DALI_HALF_BIT_US);
    }
}

static void IRAM_ATTR send_frame_bytes(const uint8_t *bytes, int nbytes) {
    taskENTER_CRITICAL(&dali_spinlock);

    line_high();
    delay_us(DALI_BIT_PERIOD_US * 2);

    send_bit(1);
    for (int b = 0; b < nbytes; b++) {
        for (int i = 7; i >= 0; i--) send_bit((bytes[b] >> i) & 1);
    }

    line_high();
    delay_us(DALI_BIT_PERIOD_US * 2);

    taskEXIT_CRITICAL(&dali_spinlock);
}

static void send_frame(uint8_t addr_byte, uint8_t cmd_byte) {
    uint8_t bytes[2] = { addr_byte, cmd_byte };
    send_frame_bytes(bytes, 2);
}


static uint16_t IRAM_ATTR receive_response(void) {
    uint32_t start  = esp_cpu_get_cycle_count();
    uint32_t per_us = esp_rom_get_cpu_ticks_per_us();
    uint32_t limit  = 9170 * per_us;
    while (rx_read() == 1) {
        if ((esp_cpu_get_cycle_count() - start) > limit) return DALI_NO_RESPONSE;
    }

    uint8_t data = 0;
    taskENTER_CRITICAL(&dali_spinlock);
    delay_us(DALI_HALF_BIT_US + DALI_HALF_BIT_US / 2);
    for (int i = 7; i >= 0; i--) {
        int first  = rx_read(); delay_us(DALI_HALF_BIT_US);
        int second = rx_read(); delay_us(DALI_HALF_BIT_US);
        if (!first && second) data |= (1 << i); 
    }
    taskEXIT_CRITICAL(&dali_spinlock);
    return data;
}


void dali_send(uint8_t addr_byte, uint8_t cmd_byte) {
    xSemaphoreTake(dali_mutex, portMAX_DELAY);
    send_frame(addr_byte, cmd_byte);
    xSemaphoreGive(dali_mutex);
    uint8_t f[2] = { addr_byte, cmd_byte };
    trace_frame(0, f, 2);
}

void dali_send_twice(uint8_t addr_byte, uint8_t cmd_byte) {
    xSemaphoreTake(dali_mutex, portMAX_DELAY);
    send_frame(addr_byte, cmd_byte);
    xSemaphoreGive(dali_mutex);
    vTaskDelay(pdMS_TO_TICKS(10));
    xSemaphoreTake(dali_mutex, portMAX_DELAY);
    send_frame(addr_byte, cmd_byte);
    xSemaphoreGive(dali_mutex);
    uint8_t f[2] = { addr_byte, cmd_byte };
    trace_frame(0, f, 2);
    trace_frame(0, f, 2);
}

uint16_t dali_send_query(uint8_t addr_byte, uint8_t cmd_byte) {
    xSemaphoreTake(dali_mutex, portMAX_DELAY);
    send_frame(addr_byte, cmd_byte);
    uint16_t resp = receive_response();
    xSemaphoreGive(dali_mutex);
    uint8_t f[2] = { addr_byte, cmd_byte };
    trace_frame(0, f, 2);
    if (resp != DALI_NO_RESPONSE) { uint8_t r = (uint8_t)(resp & 0xFF); trace_frame(1, &r, 1); }
    return resp;
}

bool dali_send_raw(uint8_t bits, const uint8_t *bytes, bool wait_for_answer, uint16_t *answer) {
    if (bits != 8 && bits != 16 && bits != 24) {
        if (answer) *answer = DALI_NO_RESPONSE;
        return false;
    }
    int nbytes = bits / 8;
    xSemaphoreTake(dali_mutex, portMAX_DELAY);
    send_frame_bytes(bytes, nbytes);
    uint16_t resp = wait_for_answer ? receive_response() : DALI_NO_RESPONSE;
    xSemaphoreGive(dali_mutex);
    trace_frame(0, bytes, (uint8_t)nbytes);
    if (wait_for_answer && resp != DALI_NO_RESPONSE) { uint8_t r = (uint8_t)(resp & 0xFF); trace_frame(1, &r, 1); }
    if (answer) *answer = resp;
    return true;
}


void dali_set_level(uint8_t short_addr, uint8_t level) {
    uint8_t addr = (short_addr << 1) & 0xFE; 
    dali_send(addr, level);
}

void dali_set_level_group(uint8_t group, uint8_t level) {
    uint8_t addr = 0x80 | ((group & 0x0F) << 1); 
    dali_send(addr, level);
}

void dali_on(uint8_t short_addr) {
    uint8_t addr = ((short_addr << 1) & 0xFE) | 0x01;
    dali_send(addr, DALI_CMD_RECALL_MAX);
}

void dali_off(uint8_t short_addr) {
    uint8_t addr = ((short_addr << 1) & 0xFE) | 0x01;
    dali_send(addr, DALI_CMD_OFF);
}

void dali_on_group(uint8_t group) {
    uint8_t addr = 0x81 | ((group & 0x0F) << 1);
    dali_send(addr, DALI_CMD_RECALL_MAX);
}

void dali_off_group(uint8_t group) {
    uint8_t addr = 0x81 | ((group & 0x0F) << 1);
    dali_send(addr, DALI_CMD_OFF);
}

void dali_broadcast_off(void) {
    dali_send(DALI_ADDR_BROADCAST_CMD, DALI_CMD_OFF);
}

uint16_t dali_query_status(uint8_t short_addr) {
    uint8_t addr = ((short_addr << 1) & 0xFE) | 0x01;
    return dali_send_query(addr, DALI_CMD_QUERY_STATUS);
}

int dali_query_level(uint8_t short_addr) {
    uint8_t addr = ((short_addr << 1) & 0xFE) | 0x01;
    uint16_t r = dali_send_query(addr, DALI_CMD_QUERY_ACTUAL_LEVEL);
    if (r == DALI_NO_RESPONSE) return -1;
    return (int)(r & 0xFF);
}


static volatile uint8_t identify_addr    = 0xFF;
static volatile bool    identify_running = false;
static TaskHandle_t     identify_handle  = NULL;

static void identify_task(void *arg) {
    while (identify_running) {
        dali_on(identify_addr);
        vTaskDelay(pdMS_TO_TICKS(400));
        dali_off(identify_addr);
        vTaskDelay(pdMS_TO_TICKS(400));
    }
    identify_handle = NULL;
    vTaskDelete(NULL);
}

void dali_identify(uint8_t short_addr) {
    identify_addr = short_addr;
    if (identify_running) return; 
    identify_running = true;
    if (xTaskCreate(identify_task, "dali_id", 2560, NULL, 5, &identify_handle) != pdPASS) {
        identify_running = false;
        ESP_LOGE(TAG, "Impossibile creare il task identify");
    }
}

void dali_identify_stop(uint8_t short_addr) {
    if (!identify_running) { dali_on(short_addr); return; }
    identify_running = false;
    for (int i = 0; i < 20 && identify_handle != NULL; i++) {
        vTaskDelay(pdMS_TO_TICKS(50));
    }
    dali_on(short_addr);
}


void dali_initialise(void) {
    dali_send_twice(DALI_SP_INITIALISE, 0x00);
}

void dali_terminate(void) {
    dali_send(DALI_SP_TERMINATE, 0x00);
}

void dali_randomise(void) {
    dali_send_twice(DALI_SP_RANDOMISE, 0x00);
    vTaskDelay(pdMS_TO_TICKS(100)); 
}

void dali_set_search_addr(uint32_t addr) {
    dali_send(DALI_SP_SEARCHADDRH, (addr >> 16) & 0xFF);
    dali_send(DALI_SP_SEARCHADDRM, (addr >>  8) & 0xFF);
    dali_send(DALI_SP_SEARCHADDRL,  addr        & 0xFF);
}

bool dali_compare(uint32_t search_addr) {
    dali_set_search_addr(search_addr);
    uint16_t r = dali_send_query(DALI_SP_COMPARE, 0x00);
    return (r == DALI_YES);
}

void dali_program_short_addr(uint8_t new_short) {
    dali_send(DALI_SP_PROGRAM_SHORT, (uint8_t)((new_short << 1) | 1));
}

void dali_withdraw(void) {
    dali_send(DALI_SP_WITHDRAW, 0x00);
}

uint8_t dali_query_short_addr(void) {
    uint16_t r = dali_send_query(DALI_SP_QUERY_SHORT, 0x00);
    if (r == DALI_NO_RESPONSE) return 0xFF;
    return (r >> 1) & 0x3F;
}

int dali_count_unaddressed(void) {
    uint16_t r = dali_send_query(DALI_ADDR_BROADCAST_CMD, DALI_CMD_QUERY_MISSING_SHORT);
    return (r == DALI_YES) ? 1 : 0;
}
