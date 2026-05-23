#include "sleep_manager.h"
#include "esp_log.h"
#include "esp_sleep.h"
#include "esp_sntp.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <time.h>
#include <sys/time.h>
#include "camera_manager.h"
#include "esp_wifi.h"
#include "driver/gpio.h"

static const char *TAG = "sleep_manager";

#define NTP_SERVER          "pool.ntp.org"
#define TARGET_HOUR         10   // 08h00
#define NTP_TIMEOUT_MS      10000

static bool s_time_synced = false;

static void sntp_callback(struct timeval *tv)
{
    s_time_synced = true;
    ESP_LOGI(TAG, "NTP time synchronized");
}

esp_err_t sleep_manager_sync_time(void)
{
    esp_sntp_setoperatingmode(SNTP_OPMODE_POLL);
    esp_sntp_setservername(0, NTP_SERVER);
    sntp_set_time_sync_notification_cb(sntp_callback);
    esp_sntp_init();

    // Aguarda sincronização com timeout
    int elapsed = 0;
    while (!s_time_synced && elapsed < NTP_TIMEOUT_MS) {
        vTaskDelay(pdMS_TO_TICKS(100));
        elapsed += 100;
    }

    esp_sntp_stop();

    if (!s_time_synced) {
        ESP_LOGW(TAG, "NTP sync timeout — sleeping for 24h as fallback");
        return ESP_FAIL;
    }

    return ESP_OK;
}

void sleep_manager_sleep_until_8am(void)
{
    // Define fuso horário Brasil (UTC-3, sem horário de verão)
    setenv("TZ", "BRT+3", 1);
    tzset();

    time_t now;
    struct tm timeinfo;
    time(&now);
    localtime_r(&now, &timeinfo);

    // Calcula segundos até as 08h00 do próximo ciclo
    int current_seconds = timeinfo.tm_hour * 3600 + timeinfo.tm_min * 60 + timeinfo.tm_sec;
    int target_seconds  = TARGET_HOUR * 3600;
    int sleep_seconds;

    if (current_seconds < target_seconds) {
        // Ainda não passou das 08h hoje
        sleep_seconds = target_seconds - current_seconds;
    } else {
        // Já passou das 08h — dorme até 08h de amanhã
        sleep_seconds = (24 * 3600) - current_seconds + target_seconds;
    }

    ESP_LOGI(TAG, "Current time: %02d:%02d:%02d — sleeping %dh%02dm until 08h00",
             timeinfo.tm_hour, timeinfo.tm_min, timeinfo.tm_sec,
             sleep_seconds / 3600, (sleep_seconds % 3600) / 60);

    uint64_t sleep_us = (uint64_t)sleep_seconds * 1000000ULL;
    esp_sleep_enable_timer_wakeup(sleep_us);
    camera_manager_deinit();

    // Desliga Wi-Fi
    esp_wifi_stop();
    esp_wifi_deinit();

    // Garante GPIOs em LOW
    gpio_set_level(GPIO_NUM_3, 0);

    // Isola todos os GPIOs para não drenar corrente
    esp_sleep_config_gpio_isolate();
    esp_sleep_pd_config(ESP_PD_DOMAIN_RTC_PERIPH, ESP_PD_OPTION_OFF);
    esp_deep_sleep_start();
}