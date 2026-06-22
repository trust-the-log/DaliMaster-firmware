#pragma once
#include <stdint.h>
#include <stddef.h>
#include "esp_err.h"

esp_err_t ota_begin(uint32_t total_size);
esp_err_t ota_write(const uint8_t *data, size_t len);
esp_err_t ota_end(void);        
void      ota_abort(void);
uint32_t  ota_received(void);
