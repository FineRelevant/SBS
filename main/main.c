#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <time.h>
#include <sys/time.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "storage.h"
#include "ds1302.h"
#include "socket.h"
#include "usb.h"

#define ENABLE_WIFI_AP  1
#define ENABLE_USB_HTTP 1

#define REG32(addr) (*(volatile uint32_t *)(addr))

#define IO_MUX_GPIO20  0x60090054UL
#define GPIO_OUT_SET   0x60091008UL
#define GPIO_OUT_CLR   0x6009100CUL
#define GPIO_DIR_SET   0x60091024UL

#define PIN20_MASK     0b00000000000100000000000000000000UL
#define MUX_FUNC_GPIO  0b00000000000000000001000000000000UL

static inline void hw_init(void) {
    REG32(IO_MUX_GPIO20) = MUX_FUNC_GPIO;
    REG32(GPIO_DIR_SET)  = PIN20_MASK;
    REG32(GPIO_OUT_CLR)  = PIN20_MASK;
}

static inline void bell_ring(uint16_t duration_ms) {
    REG32(GPIO_OUT_SET) = PIN20_MASK;
    vTaskDelay(pdMS_TO_TICKS(duration_ms));
    REG32(GPIO_OUT_CLR) = PIN20_MASK;
}

void app_main(void) {
    storage_init();
    storage_load();
    hw_init();
    ds1302_init();

    setenv("TZ", g_cfg.tz, 1);
    tzset();

    time_t rtc_ts = 0;
    if (ds1302_get_time(&rtc_ts)) {
        struct timeval tv = { .tv_sec = rtc_ts, .tv_usec = 0 };
        settimeofday(&tv, NULL);
    }

#if ENABLE_WIFI_AP
    socket_start();
#endif

#if ENABLE_USB_HTTP
    usb_start();
#endif

    int last_min = -1;

    while (1) {
        time_t now;
        struct tm tm_info;
        time(&now);
        localtime_r(&now, &tm_info);

        if (!g_cfg.holidays && tm_info.tm_year >= 124 && tm_info.tm_min != last_min) {
            last_min = tm_info.tm_min;
            uint8_t day_bit = (tm_info.tm_wday == 0) ? 0b01000000 : (1 << (tm_info.tm_wday - 1));

            for (uint8_t i = 0; i < g_cfg.event_count; i++) {
                if ((g_cfg.events[i].days_mask & day_bit) &&
                    g_cfg.events[i].hour == tm_info.tm_hour &&
                    g_cfg.events[i].minute == tm_info.tm_min) {
                    bell_ring(g_cfg.bell_duration_ms);
                    break;
                }
            }
        }

        vTaskDelay(pdMS_TO_TICKS(200));
    }
}
