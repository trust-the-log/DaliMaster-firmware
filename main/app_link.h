#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include "esp_err.h"

typedef struct app_session app_session_t;

typedef void (*app_write_fn)(void *ctx, const uint8_t *data, size_t len);

esp_err_t app_link_init(void);

app_session_t *app_link_open(app_write_fn write, void *ctx);
void           app_link_close(app_session_t *s);

void app_link_feed(app_session_t *s, const uint8_t *data, size_t len);
