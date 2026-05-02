#pragma once

#include "esp_err.h"
#include <stdbool.h>

typedef struct {
    int     level;       // percentual 0-100
    bool    is_charging; // true se alimentado via USB
    float   voltage;     // tensão lida em volts
} battery_info_t;

esp_err_t    battery_manager_read(battery_info_t *info);