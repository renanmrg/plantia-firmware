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
#include "stream_manager.h"
#include "esp_netif.h"
#include "esp_system.h"

static const char *TAG = "state_machine";

typedef enum {
    STATE_BOOT,
    STATE_PROVISIONING,
    STATE_WIFI_CONNECT,
    STATE_BOOT_NOTIFY,
    STATE_STREAM,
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
    uint8_t retry_count = 0;

    esp_reset_reason_t reset_reason  = esp_reset_reason();
    ESP_LOGI(TAG, "Reset reason: %d", reset_reason);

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
                if (wifi_manager_connect(ssid, password) == ESP_OK) {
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
                if (reset_reason == ESP_RST_DEEPSLEEP || 
                    reset_reason == ESP_RST_SW ||
                    reset_reason == ESP_RST_USB) {
                    state = STATE_CAPTURE;
                } else {
                    state = STATE_STREAM;
                }
            break;

            case STATE_STREAM:
                ESP_LOGI(TAG, "=== STREAM ===");
                {
                    // Pega o IP local
                    char local_ip[16] = {0};
                    esp_netif_t *netif = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
                    if (netif) {
                        esp_netif_ip_info_t ip_info;
                        if (esp_netif_get_ip_info(netif, &ip_info) == ESP_OK) {
                            snprintf(local_ip, sizeof(local_ip), IPSTR, IP2STR(&ip_info.ip));
                        }
                    }

                    stream_manager_start(local_ip);
                    ESP_LOGI(TAG, "Stream ativo por 2 minutos...");

                    // Aguarda /done ou timeout de 2 minutos
                    TickType_t start = xTaskGetTickCount();
                    while (xTaskGetTickCount() - start < pdMS_TO_TICKS(120000)) {
                        if (stream_manager_client_done()) {
                            ESP_LOGI(TAG, "Posicionamento confirmado");
                            break;
                        }
                        vTaskDelay(pdMS_TO_TICKS(500));
                    }

                    stream_manager_stop();
                    ESP_LOGI(TAG, "Stream encerrado");
                }
                state = STATE_CAPTURE;
                break;

            case STATE_CAPTURE:
                ESP_LOGI(TAG, "=== CAPTURE ===");
                if (retry_count >= MAX_RETRIES) {
                    ESP_LOGW(TAG, "Max retries reached — going to sleep");
                    state = STATE_SLEEP;
                    break;
                }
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
                upload_result_t result = upload_manager_send(fb);
                camera_manager_return_fb(fb);
                fb = NULL;

                if (result == UPLOAD_OK) {
                    state = STATE_SLEEP;
                }
                else if (result == UPLOAD_FAIL) {
                    retry_count++;
                    vTaskDelay(pdMS_TO_TICKS(60000));
                    state = STATE_CAPTURE;
                } else if (result == UPLOAD_RETRY) {
                    ESP_LOGW(TAG, "Device not linked — retrying in 60s");
                    vTaskDelay(pdMS_TO_TICKS(60000));
                    state = STATE_CAPTURE; // captura nova foto e tenta de novo
                } else {
                    // Erro de rede
                    if (!wifi_manager_is_connected()) {
                        state = STATE_WIFI_CONNECT;
                    } else {
                        ESP_LOGW(TAG, "Upload failed — retrying in 60s");
                        vTaskDelay(pdMS_TO_TICKS(60000));
                        state = STATE_CAPTURE;
                    }
                }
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