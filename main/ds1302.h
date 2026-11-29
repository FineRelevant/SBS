#pragma once

#include <stdbool.h>
#include <time.h>

void ds1302_init(void);
bool ds1302_get_time(time_t *out_ts);
void ds1302_set_time(time_t ts);
