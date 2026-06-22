#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"
#include "config.h"


typedef struct {
    uint8_t  addr;                 
    bool     active;                
    uint8_t  level;                 
    char     name[LAMP_NAME_MAX];   
} lamp_t;


typedef struct {
    char     ssid[64];
    char     password[64];
    bool     configured;
} wifi_cfg_t;

typedef struct {
    char     ssid[32];
    char     password[64];
    char     ip[16];        
    bool     configured;
} ap_cfg_t;


esp_err_t storage_init(void);

esp_err_t storage_save_wifi(const wifi_cfg_t *cfg);
esp_err_t storage_load_wifi(wifi_cfg_t *cfg);

esp_err_t storage_save_ap(const ap_cfg_t *cfg);
esp_err_t storage_load_ap(ap_cfg_t *cfg);

esp_err_t storage_save_lamp(const lamp_t *lamp);
esp_err_t storage_load_lamp(uint8_t addr, lamp_t *out);  
esp_err_t storage_load_lamps(lamp_t lamps[DALI_MAX_LAMPS]);
esp_err_t storage_clear_lamps(void);
