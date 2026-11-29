#include "socket.h"
#include "storage.h"
#include "web.h"
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "lwip/sockets.h"

#define TCP_RX_SIZE 4096

static void tcp_write_cb(void *ctx, const char *data, size_t len) {
    int sock = *(int *)ctx;
    send(sock, data, len, 0);
}

static void wifi_init_ap(void) {
    esp_netif_init();
    esp_event_loop_create_default();
    esp_netif_create_default_wifi_ap();

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    esp_wifi_init(&cfg);

    wifi_config_t ap_cfg = {
        .ap = {
            .ssid = "SBS-Config",
            .ssid_len = 10,
            .channel = 1,
            .max_connection = 2,
            .authmode = WIFI_AUTH_WPA2_PSK
        }
    };
    strncpy((char *)ap_cfg.ap.password, g_cfg.ap_pass, sizeof(ap_cfg.ap.password) - 1);

    esp_wifi_set_mode(WIFI_MODE_AP);
    esp_wifi_set_config(WIFI_IF_AP, &ap_cfg);
    esp_wifi_start();
}

static void socket_task(void *arg) {
    (void)arg;
    wifi_init_ap();

    int srv = socket(AF_INET, SOCK_STREAM, IPPROTO_IP);
    int opt = 1;
    setsockopt(srv, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    struct sockaddr_in addr = {
        .sin_family = AF_INET,
        .sin_addr.s_addr = htonl(INADDR_ANY),
        .sin_port = htons(80)
    };
    bind(srv, (struct sockaddr *)&addr, sizeof(addr));
    listen(srv, 2);

    static char rx_buf[TCP_RX_SIZE];

    while (1) {
        int client = accept(srv, NULL, NULL);
        if (client < 0) continue;

        int len = recv(client, rx_buf, sizeof(rx_buf) - 1, 0);
        if (len > 0) {
            *(rx_buf + len) = '\0';
            web_handle_http(rx_buf, tcp_write_cb, &client);
        }
        close(client);
    }
}

void socket_start(void) {
    xTaskCreate(socket_task, "http", 4096, NULL, 5, NULL);
}
