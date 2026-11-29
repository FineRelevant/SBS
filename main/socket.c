#include "socket.h"
#include "storage.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/time.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "lwip/sockets.h"

static void url_decode(char *dst, const char *src, size_t max_len) {
    size_t i = 0;
    while (*src && i + 1 < max_len) {
        if (*src == '+') {
            dst[i++] = ' ';
            src++;
        } else if (*src == '%' && *(src + 1) && *(src + 2)) {
            char hex[3] = { *(src + 1), *(src + 2), 0 };
            dst[i++] = (char)strtol(hex, NULL, 16);
            src += 3;
        } else {
            dst[i++] = *src++;
        }
    }
    dst[i] = '\0';
}

static bool get_param(const char *body, const char *key, char *out, size_t out_len) {
    size_t klen = strlen(key);
    const char *p = body;
    while ((p = strstr(p, key)) != NULL) {
        if ((p == body || *(p - 1) == '&') && *(p + klen) == '=') {
            const char *val = p + klen + 1;
            const char *end = strchr(val, '&');
            size_t vlen = end ? (size_t)(end - val) : strlen(val);
            char raw[128];
            if (vlen >= sizeof(raw)) vlen = sizeof(raw) - 1;
            memcpy(raw, val, vlen);
            raw[vlen] = '\0';
            url_decode(out, raw, out_len);
            return true;
        }
        p += klen;
    }
    return false;
}

static void parse_post(const char *body) {
    char buf[128];
    if (get_param(body, "ts", buf, sizeof(buf))) {
        long long ts = atoll(buf);
        if (ts > 1700000000LL) {
            struct timeval tv = { .tv_sec = (time_t)ts, .tv_usec = 0 };
            settimeofday(&tv, NULL);
        }
    }
    if (get_param(body, "pass", buf, sizeof(buf)) && strlen(buf) >= 8) {
        strncpy(g_cfg.ap_pass, buf, sizeof(g_cfg.ap_pass) - 1);
    }
    if (get_param(body, "tz", buf, sizeof(buf)) && *buf) {
        strncpy(g_cfg.tz, buf, sizeof(g_cfg.tz) - 1);
        setenv("TZ", g_cfg.tz, 1);
        tzset();
    }
    if (get_param(body, "dur", buf, sizeof(buf))) {
        int d = atoi(buf);
        if (d >= 100 && d <= 30000) g_cfg.bell_duration_ms = (uint16_t)d;
    }

    uint8_t count = 0;
    for (uint8_t i = 0; i < MAX_BELL_EVENTS; i++) {
        char k_time[8];
        snprintf(k_time, sizeof(k_time), "t%u", i);
        if (get_param(body, k_time, buf, sizeof(buf)) && strlen(buf) == 5 && *(buf + 2) == ':') {
            uint8_t h = (uint8_t)atoi(buf);
            uint8_t m = (uint8_t)atoi(buf + 3);
            if (h < 24 && m < 60) {
                g_cfg.events[count].hour = h;
                g_cfg.events[count].minute = m;
                uint8_t mask = 0;
                for (uint8_t d = 0; d < 7; d++) {
                    char k_day[12];
                    snprintf(k_day, sizeof(k_day), "d%u_%u", i, d);
                    if (get_param(body, k_day, buf, sizeof(buf))) mask |= (1 << d);
                }
                g_cfg.events[count].days_mask = mask ? mask : 0b00011111;
                count++;
            }
        }
    }
    g_cfg.event_count = count;
    storage_save();
}

static void send_html(int sock) {
    const char *hdr =
        "HTTP/1.1 200 OK\r\n"
        "Content-Type: text/html; charset=utf-8\r\n"
        "Connection: close\r\n\r\n"
        "<!DOCTYPE html><html><head><meta name='viewport' content='width=device-width,initial-scale=1'>"
        "<style>body{font-family:sans-serif;max-width:480px;margin:10px auto;padding:0 10px}"
        "input{margin:3px 0}table{width:100%;border-collapse:collapse}td,th{border:1px solid #ccc;padding:4px;text-align:center}</style></head><body>"
        "<h3>SBS Config</h3><form method='POST' onsubmit=\"document.getElementById('ts').value=Math.floor(Date.now()/1000)\">"
        "<input type='hidden' id='ts' name='ts'>";
    send(sock, hdr, strlen(hdr), 0);

    char line[512];
    snprintf(line, sizeof(line),
        "AP Pass (min 8):<br><input name='pass' type='password' value='%s'><br>"
        "TZ:<br><input name='tz' value='%s'><br>"
        "Bell (ms):<br><input name='dur' type='number' value='%u'><br><br>"
        "<table><tr><th>#</th><th>Time</th><th>Пн</th><th>Вт</th><th>Ср</th><th>Чт</th><th>Пт</th><th>Сб</th><th>Вс</th></tr>",
        g_cfg.ap_pass, g_cfg.tz, g_cfg.bell_duration_ms);
    send(sock, line, strlen(line), 0);

    for (uint8_t i = 0; i < MAX_BELL_EVENTS; i++) {
        char t_val[8] = "";
        uint8_t mask = 0b00011111;
        if (i < g_cfg.event_count) {
            snprintf(t_val, sizeof(t_val), "%02u:%02u", g_cfg.events[i].hour, g_cfg.events[i].minute);
            mask = g_cfg.events[i].days_mask;
        }
        int len = snprintf(line, sizeof(line), "<tr><td>%u</td><td><input type='time' name='t%u' value='%s'></td>", i + 1, i, t_val);
        for (uint8_t d = 0; d < 7; d++) {
            len += snprintf(line + len, sizeof(line) - len, "<td><input type='checkbox' name='d%u_%u' %s></td>",
                            i, d, (mask & (1 << d)) ? "checked" : "");
        }
        len += snprintf(line + len, sizeof(line) - len, "</tr>");
        send(sock, line, len, 0);
    }

    const char *ftr = "</table><br><button type='submit'>Save</button></form></body></html>";
    send(sock, ftr, strlen(ftr), 0);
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

    static char rx_buf[4096];

    while (1) {
        int client = accept(srv, NULL, NULL);
        if (client < 0) continue;

        int len = recv(client, rx_buf, sizeof(rx_buf) - 1, 0);
        if (len > 0) {
            *(rx_buf + len) = '\0';
            if (strncmp(rx_buf, "POST ", 5) == 0) {
                char *body = strstr(rx_buf, "\r\n\r\n");
                if (body) parse_post(body + 4);
            }
            send_html(client);
        }
        close(client);
    }
}

void socket_start(void) {
    xTaskCreate(socket_task, "http", 4096, NULL, 5, NULL);
}
