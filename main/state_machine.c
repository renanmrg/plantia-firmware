#include "state_machine.h"
#include "config.h"
#include "nvs_manager.h"
#include "provisioning_manager.h"
#include "wifi_manager.h"
#include "boot_manager.h"
#include "camera_manager.h"
#include "upload_manager.h"
#include "sleep_manager.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "state_machine";

typedef enum {
    STATE_BOOT,
    STATE_PROVISIONING,
    STATE_WIFI_CONNECT,
    STATE_BOOT_NOTIFY,
    STATE_CAPTURE,
    STATE_UPLOAD,
    STATE_SLEEP,
    STATE_ERROR,
} app_state_t;

void state_machine_run(void)
{
    app_state_t state = STATE_BOOT;
    camera_fb_t *fb = NULL;
    char ssid[64] = {0};
    char password[64] = {0};

    while (1) {
        switch (state) {

            case STATE_BOOT:
                ESP_LOGI(TAG, "=== BOOT ===");
                nvs_manager_init();
                wifi_manager_init();
                if (camera_manager_init() != ESP_OK) {
                    ESP_LOGE(TAG, "Camera init failed");
                    state = STATE_ERROR;
                    break;
                }
                if (provisioning_manager_is_provisioned()) {
                    state = STATE_WIFI_CONNECT;
                } else {
                    state = STATE_PROVISIONING;
                }
                break;

            case STATE_PROVISIONING:
                ESP_LOGI(TAG, "=== BLE PROVISIONING ===");
                provisioning_manager_start();
                ESP_LOGI(TAG, "Provisioning complete — restarting...");
                provisioning_manager_deinit();
                vTaskDelay(pdMS_TO_TICKS(500));
                esp_restart();
                break;

            case STATE_WIFI_CONNECT:
                ESP_LOGI(TAG, "=== WIFI CONNECT ===");
                nvs_manager_get_wifi_credentials(ssid, sizeof(ssid), password, sizeof(password));
                ESP_LOGI(TAG, "Read from NVS — SSID: '%s' pass len: %d", ssid, strlen(password));
                if (wifi_manager_connect("MRG", "nico230512") == ESP_OK) {
                    state = STATE_BOOT_NOTIFY;
                } else {
                    ESP_LOGE(TAG, "Wi-Fi failed, retrying in 10s...");
                    vTaskDelay(pdMS_TO_TICKS(10000));
                    state = STATE_WIFI_CONNECT;
                }
                break;

            case STATE_BOOT_NOTIFY:
                ESP_LOGI(TAG, "=== BOOT NOTIFY ===");
                boot_manager_notify();
                state = STATE_CAPTURE;
                break;

            case STATE_CAPTURE:
                ESP_LOGI(TAG, "=== CAPTURE ===");
                fb = camera_manager_capture();
                if (fb != NULL) {
                    state = STATE_UPLOAD;
                } else {
                    ESP_LOGE(TAG, "Capture failed, going to sleep");
                    state = STATE_SLEEP;
                }
                break;

            case STATE_UPLOAD:
                ESP_LOGI(TAG, "=== UPLOAD ===");
                if (upload_manager_send(fb) != ESP_OK) {
                    ESP_LOGW(TAG, "Upload failed");
                    if (!wifi_manager_is_connected()) {
                        state = STATE_WIFI_CONNECT;
                        camera_manager_return_fb(fb);
                        fb = NULL;
                        break;
                    }
                }
                camera_manager_return_fb(fb);
                fb = NULL;
                state = STATE_SLEEP;
                break;

            case STATE_SLEEP:
                ESP_LOGI(TAG, "=== SLEEP ===");
                sleep_manager_sync_time();
                sleep_manager_sleep_until_8am();
                // Não chega aqui — deep sleep reinicia o chip
                break;

            case STATE_ERROR:
                ESP_LOGE(TAG, "=== ERROR — restarting in 30s ===");
                vTaskDelay(pdMS_TO_TICKS(30000));
                esp_restart();
                break;
        }
    }
}