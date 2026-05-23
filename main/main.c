#include "state_machine.h"
#include "camera_manager.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "driver/gpio.h"

#define LED_PIN GPIO_NUM_21

static const char *TAG = "main";

static void main_task(void *arg)
{
    state_machine_run();
    vTaskDelete(NULL);
}

void app_main(void)
{
    // Blink LED 3x para indicar boot
    gpio_set_direction(LED_PIN, GPIO_MODE_OUTPUT);
    for (int i = 0; i < 3; i++) {
        gpio_set_level(LED_PIN, 0);
        vTaskDelay(pdMS_TO_TICKS(200));
        gpio_set_level(LED_PIN, 1);
        vTaskDelay(pdMS_TO_TICKS(200));
    }

    ESP_LOGI(TAG, "PlantIA firmware starting...");
    xTaskCreate(main_task, "main_task", 8192, NULL, 5, NULL);
}