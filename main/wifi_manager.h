#pragma once
#include <stdbool.h>
#include <stddef.h>
#include "esp_err.h"


esp_err_t wifi_manager_init(void);

esp_err_t wifi_manager_connect_sta(const char *ssid, const char *password);

bool wifi_manager_is_sta_connected(void);

esp_err_t wifi_manager_get_ip(char *buf, size_t len);

const char *wifi_manager_ap_ssid(void);
