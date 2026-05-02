#include "state_machine.h"
#include "camera_manager.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"

static const char *TAG = "main";

static void main_task(void *arg)
{
    state_machine_run();
    vTaskDelete(NULL);
}

void app_main(void)
{
    ESP_LOGI(TAG, "PlantIA firmware starting...");
    xTaskCreate(main_task, "main_task", 8192, NULL, 5, NULL);
}