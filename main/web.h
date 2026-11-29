#pragma once

#include <stddef.h>

typedef void (*web_write_fn)(void *ctx, const char *data, size_t len);

void web_handle_http(const char *req, web_write_fn write_cb, void *ctx);
