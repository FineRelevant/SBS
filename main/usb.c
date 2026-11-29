#include "usb.h"
#include "web.h"
#include <string.h>
#include <stdlib.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/usb_serial_jtag.h"

#define USB_RX_SIZE 4096

static void usb_write_cb(void *ctx, const char *data, size_t len) {
    (void)ctx;
    size_t sent = 0;
    while (sent < len) {
        int w = usb_serial_jtag_write_bytes(data + sent, len - sent, pdMS_TO_TICKS(100));
        if (w <= 0) break;
        sent += (size_t)w;
    }
}

static size_t get_content_length(const char *hdr) {
    const char *p = strstr(hdr, "Content-Length:");
    if (!p) p = strstr(hdr, "content-length:");
    if (!p) return 0;
    return (size_t)atoi(p + 15);
}

static void usb_task(void *arg) {
    (void)arg;
    usb_serial_jtag_driver_config_t cfg = {
        .rx_buffer_size = 2048,
        .tx_buffer_size = 2048
    };
    usb_serial_jtag_driver_install(&cfg);

    static char rx_buf[USB_RX_SIZE];
    size_t pos = 0;

    while (1) {
        int r = usb_serial_jtag_read_bytes(rx_buf + pos, sizeof(rx_buf) - 1 - pos, pdMS_TO_TICKS(50));
        if (r > 0) {
            pos += (size_t)r;
            *(rx_buf + pos) = '\0';

            char *hdr_end = strstr(rx_buf, "\r\n\r\n");
            if (hdr_end) {
                size_t hdr_len = (size_t)(hdr_end - rx_buf) + 4;
                size_t body_len = get_content_length(rx_buf);
                if (pos >= hdr_len + body_len) {
                    web_handle_http(rx_buf, usb_write_cb, NULL);
                    pos = 0;
                }
            } else if (pos >= sizeof(rx_buf) - 1) {
                pos = 0;
            }
        }
    }
}

void usb_start(void) {
    xTaskCreate(usb_task, "usb_http", 4096, NULL, 5, NULL);
}
