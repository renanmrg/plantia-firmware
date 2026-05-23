#include "battery_manager.h"
#include "esp_log.h"
#include "esp_adc/adc_oneshot.h"
#include "driver/gpio.h"
#include <math.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "battery_manager";

// XIAO ESP32S3 Sense — pinos de bateria
#define BAT_ADC_ENABLE_GPIO     GPIO_NUM_3
#define BAT_ADC_CHANNEL         ADC_CHANNEL_6   // GPIO7 = ADC1 canal 6
#define BAT_ADC_ATTEN           ADC_ATTEN_DB_12 // range até ~3.3V no pino

// A tensão é dividida por um voltage divider 1:2 no hardware do XIAO
// então a tensão real da bateria é o dobro do lido no ADC
#define BAT_VOLTAGE_DIVIDER     2.0f

// Tensões de referência LiPo 3.7V
#define BAT_VOLTAGE_MAX         4.2f
#define BAT_VOLTAGE_MIN         3.0f

// Tensão acima disso indica alimentação USB
#define BAT_CHARGING_THRESHOLD  4.3f

// esp_err_t battery_manager_read(battery_info_t *info)
// {
//     // Habilita o pino de leitura da bateria
//     gpio_set_direction(BAT_ADC_ENABLE_GPIO, GPIO_MODE_OUTPUT);
//     gpio_set_level(BAT_ADC_ENABLE_GPIO, 1);

//     // Pequeno delay para estabilizar
//     vTaskDelay(pdMS_TO_TICKS(10));

//     // Configura ADC
//     adc_oneshot_unit_handle_t adc_handle;
//     adc_oneshot_unit_init_cfg_t unit_cfg = {
//         .unit_id = ADC_UNIT_1,
//     };
//     ESP_ERROR_CHECK(adc_oneshot_new_unit(&unit_cfg, &adc_handle));

//     adc_oneshot_chan_cfg_t chan_cfg = {
//         .atten    = BAT_ADC_ATTEN,
//         .bitwidth = ADC_BITWIDTH_DEFAULT,
//     };
//     ESP_ERROR_CHECK(adc_oneshot_config_channel(adc_handle, BAT_ADC_CHANNEL, &chan_cfg));

//     // Lê o valor ADC (média de 4 amostras)
//     int adc_raw = 0;
//     int sample;
//     for (int i = 0; i < 4; i++) {
//         adc_oneshot_read(adc_handle, BAT_ADC_CHANNEL, &sample);
//         adc_raw += sample;
//     }
//     adc_raw /= 4;

//     adc_oneshot_del_unit(adc_handle);

//     // Desabilita o pino para não drenar a bateria
//     gpio_set_level(BAT_ADC_ENABLE_GPIO, 0);

//     // Converte raw para tensão (ADC 12-bit = 0-4095, referência 3.3V)
//     float adc_voltage = (adc_raw / 4095.0f) * 3.3f;
//     float battery_voltage = adc_voltage * BAT_VOLTAGE_DIVIDER;

//     ESP_LOGI(TAG, "ADC raw: %d, adc_voltage: %.3f, battery_voltage: %.3f",
//          adc_raw, adc_voltage, battery_voltage);

//     // Calcula percentual
//     float clamped = fmaxf(BAT_VOLTAGE_MIN, fminf(BAT_VOLTAGE_MAX, battery_voltage));
//     int level = (int)((clamped - BAT_VOLTAGE_MIN) / (BAT_VOLTAGE_MAX - BAT_VOLTAGE_MIN) * 100.0f);

//     info->voltage     = battery_voltage;
//     info->level       = level;
//     info->is_charging = (battery_voltage >= BAT_CHARGING_THRESHOLD);

//     ESP_LOGI(TAG, "Battery: %.2fV — %d%% — %s",
//              battery_voltage, level,
//              info->is_charging ? "charging" : "on battery");

//     return ESP_OK;
// }

esp_err_t battery_manager_read(battery_info_t *info)
{
    info->voltage     = 0;
    info->level       = 0;
    info->is_charging = false;
    ESP_LOGW(TAG, "Battery monitoring not available on this hardware");
    return ESP_OK;
}