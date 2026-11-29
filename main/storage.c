#include "storage.h"
#include "nvs_flash.h"
#include "nvs.h"
#include <string.h>

#define NVS_NS  "sbs"
#define NVS_KEY "cfg"

app_config_t g_cfg;

static void set_defaults(void) {
    memset(&g_cfg, 0, sizeof(g_cfg));
    strcpy(g_cfg.ap_pass, "12345678");
    strcpy(g_cfg.tz, "MSK-3");
    g_cfg.bell_duration_ms = 3000;

    const uint8_t def[6][2] = {
        {8, 30}, {9, 15},
        {9, 25}, {10, 10},
        {10, 25}, {11, 10}
    };
    g_cfg.event_count = 6;
    for (uint8_t i = 0; i < g_cfg.event_count; i++) {
        g_cfg.events[i].hour = def[i][0];
        g_cfg.events[i].minute = def[i][1];
        g_cfg.events[i].days_mask = 0b00011111;
    }
}

esp_err_t storage_init(void) {
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        nvs_flash_erase();
        err = nvs_flash_init();
    }
    return err;
}

void storage_load(void) {
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READONLY, &h) != ESP_OK) {
        set_defaults();
        return;
    }

    size_t len = sizeof(g_cfg);
    esp_err_t err = nvs_get_blob(h, NVS_KEY, &g_cfg, &len);
    nvs_close(h);

    if (err != ESP_OK || len != sizeof(g_cfg) || g_cfg.event_count > MAX_BELL_EVENTS) {
        set_defaults();
    }
}

esp_err_t storage_save(void) {
    nvs_handle_t h;
    esp_err_t err = nvs_open(NVS_NS, NVS_READWRITE, &h);
    if (err != ESP_OK) return err;

    err = nvs_set_blob(h, NVS_KEY, &g_cfg, sizeof(g_cfg));
    if (err == ESP_OK) err = nvs_commit(h);
    nvs_close(h);
    return err;
}
