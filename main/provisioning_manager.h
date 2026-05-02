#pragma once

#include "esp_err.h"
#include <stdbool.h>

esp_err_t provisioning_manager_start(void);
bool      provisioning_manager_is_provisioned(void);
void      provisioning_manager_deinit(void);