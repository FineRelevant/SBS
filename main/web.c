#include "web.h"
#include "storage.h"
#include "ds1302.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <time.h>
#include <sys/time.h>

#define HEX_BUF_LEN   3
#define PARAM_BUF_LEN 128
#define KEY_BUF_LEN   16
#define LINE_BUF_LEN  512
#define TIME_BUF_LEN  8
#define STAT_BUF_LEN  128

static void url_decode(char *dst, const char *src, size_t max_len) {
    size_t i = 0;
    while (*src && i + 1 < max_len) {
        if (*src == '+') {
            dst[i++] = ' ';
            src++;
        } else if (*src == '%' && *(src + 1) && *(src + 2)) {
            char hex[HEX_BUF_LEN] = { *(src + 1), *(src + 2), 0 };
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
            char raw[PARAM_BUF_LEN];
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
    char buf[PARAM_BUF_LEN];

    if (get_param(body, "act", buf, sizeof(buf)) && strcmp(buf, "hol") == 0) {
        g_cfg.holidays = !g_cfg.holidays;
        storage_save();
        return;
    }

    if (get_param(body, "ts", buf, sizeof(buf))) {
        long long ts = atoll(buf);
        if (ts > 1700000000LL) {
            struct timeval tv = { .tv_sec = (time_t)ts, .tv_usec = 0 };
            settimeofday(&tv, NULL);
            ds1302_set_time((time_t)ts);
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
        char k_time[KEY_BUF_LEN];
        snprintf(k_time, sizeof(k_time), "t%u", i);
        if (get_param(body, k_time, buf, sizeof(buf)) && strlen(buf) == 5 && *(buf + 2) == ':') {
            uint8_t h = (uint8_t)atoi(buf);
            uint8_t m = (uint8_t)atoi(buf + 3);
            if (h < 24 && m < 60) {
                g_cfg.events[count].hour = h;
                g_cfg.events[count].minute = m;
                uint8_t mask = 0;
                for (uint8_t d = 0; d < 7; d++) {
                    char k_day[KEY_BUF_LEN];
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

static void format_status(char *out, size_t out_len) {
    time_t now;
    struct tm tm_info;
    time(&now);
    localtime_r(&now, &tm_info);

    if (tm_info.tm_year < 124) {
        snprintf(out, out_len, "RTC: not synced (press Save to sync from device)");
        return;
    }
    if (g_cfg.holidays) {
        snprintf(out, out_len, "Now: %02d:%02d:%02d | HOLIDAYS (bells muted)",
                 tm_info.tm_hour, tm_info.tm_min, tm_info.tm_sec);
        return;
    }

    int now_sec = tm_info.tm_hour * 3600 + tm_info.tm_min * 60 + tm_info.tm_sec;
    int today_idx = (tm_info.tm_wday == 0) ? 6 : (tm_info.tm_wday - 1);
    int best_diff = 8 * 86400;

    for (int d_off = 0; d_off < 7; d_off++) {
        uint8_t day_bit = (uint8_t)(1 << ((today_idx + d_off) % 7));
        for (uint8_t i = 0; i < g_cfg.event_count; i++) {
            if (g_cfg.events[i].days_mask & day_bit) {
                int ev_sec = g_cfg.events[i].hour * 3600 + g_cfg.events[i].minute * 60;
                int diff = d_off * 86400 + ev_sec - now_sec;
                if (diff > 0 && diff < best_diff) {
                    best_diff = diff;
                }
            }
        }
        if (best_diff < 86400) break;
    }

    if (best_diff < 8 * 86400) {
        int h = best_diff / 3600;
        int m = (best_diff % 3600) / 60;
        int s = best_diff % 60;
        snprintf(out, out_len, "Now: %02d:%02d:%02d | Next bell in: %02d:%02d:%02d",
                 tm_info.tm_hour, tm_info.tm_min, tm_info.tm_sec, h, m, s);
    } else {
        snprintf(out, out_len, "Now: %02d:%02d:%02d | No active bells",
                 tm_info.tm_hour, tm_info.tm_min, tm_info.tm_sec);
    }
}

void web_handle_http(const char *req, web_write_fn write_cb, void *ctx) {
    if (strncmp(req, "POST ", 5) == 0) {
        const char *body = strstr(req, "\r\n\r\n");
        if (body) parse_post(body + 4);
    }

    char stat[STAT_BUF_LEN];
    format_status(stat, sizeof(stat));

    const char *hdr =
        "HTTP/1.1 200 OK\r\n"
        "Content-Type: text/html; charset=utf-8\r\n"
        "Connection: close\r\n\r\n"
        "<!DOCTYPE html><html><head><meta name='viewport' content='width=device-width,initial-scale=1'>"
        "<style>body{font-family:sans-serif;max-width:480px;margin:10px auto;padding:0 10px}"
        "input{margin:3px 0}table{width:100%;border-collapse:collapse}td,th{border:1px solid #ccc;padding:4px;text-align:center}"
        ".st{background:#f0f0f0;padding:8px;margin-bottom:10px;font-weight:bold}</style></head><body>"
        "<h3>SBS Config</h3>";
    write_cb(ctx, hdr, strlen(hdr));

    char line[LINE_BUF_LEN];
    int n = snprintf(line, sizeof(line),
        "<div class='st'>%s</div>"
        "<form method='POST' style='margin-bottom:10px'>"
        "<input type='hidden' name='act' value='hol'>"
        "<button type='submit'>Holidays: %s</button></form>"
        "<form method='POST' onsubmit=\"document.getElementById('ts').value=Math.floor(Date.now()/1000)\">"
        "<input type='hidden' id='ts' name='ts'>"
        "AP Pass (min 8):<br><input name='pass' type='password' value='%s'><br>"
        "TZ:<br><input name='tz' value='%s'><br>"
        "Bell (ms):<br><input name='dur' type='number' value='%u'><br><br>"
        "<table><tr><th>#</th><th>Time</th><th>Пн</th><th>Вт</th><th>Ср</th><th>Чт</th><th>Пт</th><th>Сб</th><th>Вс</th></tr>",
        stat, g_cfg.holidays ? "ON (Click to Resume)" : "OFF (Click to Mute)",
        g_cfg.ap_pass, g_cfg.tz, g_cfg.bell_duration_ms);
    write_cb(ctx, line, (size_t)n);

    for (uint8_t i = 0; i < MAX_BELL_EVENTS; i++) {
        char t_val[TIME_BUF_LEN] = "";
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
        write_cb(ctx, line, (size_t)len);
    }

    const char *ftr = "</table><br><button type='submit'>Save & Sync Time</button></form></body></html>";
    write_cb(ctx, ftr, strlen(ftr));
}

