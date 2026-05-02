#pragma once

#include "esp_err.h"

esp_err_t sleep_manager_sync_time(void);
void      sleep_manager_sleep_until_8am(void);