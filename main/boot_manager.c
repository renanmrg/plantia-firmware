#include "boot_manager.h"
#include "battery_manager.h"
#include "config.h"
#include "esp_log.h"
#include "esp_http_client.h"
#include "esp_wifi.h"
#include <stdio.h>
#include <string.h>

static const char *TAG = "boot_manager";

esp_err_t boot_manager_notify(void)
{
    // Gera o serial a partir do MAC
    uint8_t mac[6];
    esp_wifi_get_mac(WIFI_IF_STA, mac);
    char serial[13];
    snprintf(serial, sizeof(serial), "%02x%02x%02x%02x%02x%02x",
             mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);

    // Lê bateria
    battery_info_t bat = {0};
    battery_manager_read(&bat);

    // Monta o JSON
    char body[512];
    snprintf(body, sizeof(body),
             "{\"serial\":\"%s\","
             "\"firmwareVersion\":\"%s\","
             "\"hardwareVersion\":\"%s\","
             "\"batteryLevel\":%d,"
             "\"isCharging\":%s}",
             serial,
             PLANTIA_FIRMWARE_VERSION,
             PLANTIA_HARDWARE_VERSION,
             bat.level,
             bat.is_charging ? "true" : "false");

    // Monta a URL
    char url[128];
    snprintf(url, sizeof(url), "%s%s", CONFIG_PLANTIA_API_BASE_URL, API_BOOT_ENDPOINT);

    esp_http_client_config_t config = {
        .url    = url,
        .method = HTTP_METHOD_POST,
    };

    esp_http_client_handle_t client = esp_http_client_init(&config);
    esp_http_client_set_header(client, "Content-Type", "application/json");
    esp_http_client_set_post_field(client, body, strlen(body));

    esp_err_t ret = esp_http_client_perform(client);
    if (ret == ESP_OK) {
        int status = esp_http_client_get_status_code(client);
        if (status == 200) {
            ESP_LOGI(TAG, "Boot notify OK — serial: %s, battery: %d%%, charging: %s",
                     serial, bat.level, bat.is_charging ? "yes" : "no");
        } else {
            ESP_LOGW(TAG, "Boot notify returned HTTP %d", status);
        }
    } else {
        ESP_LOGE(TAG, "Boot notify failed: %s", esp_err_to_name(ret));
    }

    esp_http_client_cleanup(client);
    return ESP_OK;
}