#pragma once

#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"

#define MAX_BELL_EVENTS 32

typedef struct {
    uint8_t hour;
    uint8_t minute;
    uint8_t days_mask;
} bell_event_t;

typedef struct {
    char ap_pass[64];
    char tz[48];
    uint16_t bell_duration_ms;
    uint8_t event_count;
    bell_event_t events[MAX_BELL_EVENTS];
} app_config_t;

extern app_config_t g_cfg;

esp_err_t storage_init(void);
void storage_load(void);
esp_err_t storage_save(void);
