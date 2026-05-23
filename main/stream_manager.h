#pragma once

#include "esp_err.h"
#include <stdbool.h>

esp_err_t stream_manager_start(const char *ip);
void      stream_manager_stop(void);
bool      stream_manager_client_done(void);