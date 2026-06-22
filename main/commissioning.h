#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"
#include "storage.h"


typedef enum {
    COMM_IDLE,
    COMM_SCANNING,        
    COMM_WAITING_USER,    
    COMM_DONE,
    COMM_ERROR,
} comm_state_t;

typedef struct {
    comm_state_t state;
    int          found_count;        
    int          remaining;      
    uint32_t     current_random;    
    char         error_msg[64];
} comm_status_t;

// ── API pubblica ──────────────────────────────────────────────────────────────

esp_err_t commissioning_start(void);
esp_err_t commissioning_assign(uint8_t short_addr, const char *name);
esp_err_t commissioning_skip(void);
esp_err_t commissioning_finish(void);
void      commissioning_get_status(comm_status_t *out);