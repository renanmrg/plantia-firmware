#include "nvs_manager.h"
#include "config.h"
#include "nvs_flash.h"
#include "nvs.h"
#include "esp_log.h"

static const char *TAG = "nvs_manager";

esp_err_t nvs_manager_init(void)
{
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_LOGW(TAG, "NVS partition truncated, erasing...");
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    return ret;
}

esp_err_t nvs_manager_get_wifi_credentials(char *ssid, size_t ssid_len, char *password, size_t pass_len)
{
    nvs_handle_t handle;
    esp_err_t ret = nvs_open(NVS_NAMESPACE, NVS_READONLY, &handle);
    if (ret != ESP_OK) return ret;

    ret = nvs_get_str(handle, NVS_KEY_WIFI_SSID, ssid, &ssid_len);
    if (ret != ESP_OK) goto cleanup;

    ret = nvs_get_str(handle, NVS_KEY_WIFI_PASS, password, &pass_len);

cleanup:
    nvs_close(handle);
    return ret;
}

esp_err_t nvs_manager_set_wifi_credentials(const char *ssid, const char *password)
{
    nvs_handle_t handle;
    esp_err_t ret = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &handle);
    if (ret != ESP_OK) return ret;

    ret = nvs_set_str(handle, NVS_KEY_WIFI_SSID, ssid);
    if (ret != ESP_OK) goto cleanup;

    ret = nvs_set_str(handle, NVS_KEY_WIFI_PASS, password);
    if (ret != ESP_OK) goto cleanup;

    ret = nvs_commit(handle);

cleanup:
    nvs_close(handle);
    return ret;
}

bool nvs_manager_has_wifi_credentials(void)
{
    char ssid[64];
    char pass[64];
    return nvs_manager_get_wifi_credentials(ssid, sizeof(ssid), pass, sizeof(pass)) == ESP_OK;
}