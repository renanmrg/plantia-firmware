#pragma once

#include "esp_err.h"
#include <stdbool.h>

esp_err_t nvs_manager_init(void);
esp_err_t nvs_manager_get_wifi_credentials(char *ssid, size_t ssid_len, char *password, size_t pass_len);
esp_err_t nvs_manager_set_wifi_credentials(const char *ssid, const char *password);
bool      nvs_manager_has_wifi_credentials(void);