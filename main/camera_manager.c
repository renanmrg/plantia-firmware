#include "camera_manager.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"

static const char *TAG = "camera_manager";

// Pinagem XIAO ESP32S3 Sense — OV2640
#define CAM_PIN_PWDN    -1
#define CAM_PIN_RESET   -1
#define CAM_PIN_XCLK    10
#define CAM_PIN_SIOD    40
#define CAM_PIN_SIOC    39
#define CAM_PIN_D7      48
#define CAM_PIN_D6      11
#define CAM_PIN_D5      12
#define CAM_PIN_D4      14
#define CAM_PIN_D3      16
#define CAM_PIN_D2      18
#define CAM_PIN_D1      17
#define CAM_PIN_D0      15
#define CAM_PIN_VSYNC   38
#define CAM_PIN_HREF    47
#define CAM_PIN_PCLK    13

esp_err_t camera_manager_init(void)
{
    camera_config_t config = {
        .pin_pwdn     = CAM_PIN_PWDN,
        .pin_reset    = CAM_PIN_RESET,
        .pin_xclk     = CAM_PIN_XCLK,
        .pin_sccb_sda = CAM_PIN_SIOD,
        .pin_sccb_scl = CAM_PIN_SIOC,
        .pin_d7       = CAM_PIN_D7,
        .pin_d6       = CAM_PIN_D6,
        .pin_d5       = CAM_PIN_D5,
        .pin_d4       = CAM_PIN_D4,
        .pin_d3       = CAM_PIN_D3,
        .pin_d2       = CAM_PIN_D2,
        .pin_d1       = CAM_PIN_D1,
        .pin_d0       = CAM_PIN_D0,
        .pin_vsync    = CAM_PIN_VSYNC,
        .pin_href     = CAM_PIN_HREF,
        .pin_pclk     = CAM_PIN_PCLK,

        .xclk_freq_hz = 20000000,
        .ledc_timer   = LEDC_TIMER_0,
        .ledc_channel = LEDC_CHANNEL_0,

        .pixel_format = PIXFORMAT_JPEG,
        .frame_size   = FRAMESIZE_SVGA,   // 640x480 — bom equilíbrio qualidade/tamanho
        .jpeg_quality = 10,              // 0-63, menor = melhor qualidade
        .fb_count     = 1,
        .fb_location  = CAMERA_FB_IN_PSRAM,
        .grab_mode    = CAMERA_GRAB_WHEN_EMPTY,
    };

    esp_err_t ret = esp_camera_init(&config);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Camera init failed: %s", esp_err_to_name(ret));
    } else {
        ESP_LOGI(TAG, "Camera initialized — VGA JPEG");

        // Ajustes de imagem para OV3660
        sensor_t *s = esp_camera_sensor_get();
        if (s != NULL) {
            s->set_whitebal(s, 1);
            s->set_awb_gain(s, 1);
            s->set_wb_mode(s, 2); // modo "cloudy" tende a corrigir o verde no OV3660
            s->set_exposure_ctrl(s, 1);
            s->set_aec2(s, 1);
            s->set_gain_ctrl(s, 1);
            
            s->set_colorbar(s, 0);
            s->set_special_effect(s, 0); // sem efeitos especiais
            s->set_saturation(s, -1);     // saturação normal
            s->set_brightness(s, -1);     // brilho normal
            s->set_contrast(s, 1);       // contraste normal
            s->set_sharpness(s, 1);      // +1 — nitidez
        }
    }
    return ret;
}

camera_fb_t *camera_manager_capture(void)
{
    camera_fb_t *fb = esp_camera_fb_get();
    if (!fb) {
        ESP_LOGE(TAG, "Camera capture failed");
        return NULL;
    }
    ESP_LOGI(TAG, "Captured frame — size: %zu bytes", fb->len);
    return fb;
}

void camera_manager_return_fb(camera_fb_t *fb)
{
    esp_camera_fb_return(fb);
}

void camera_manager_deinit(void)
{
    sensor_t *s = esp_camera_sensor_get();
    if (s != NULL) {
        // Software power down — registrador 0x3008 bit 6 = 1
        s->set_reg(s, 0x3008, 0x40, 0x40);
        vTaskDelay(pdMS_TO_TICKS(20));
        ESP_LOGI(TAG, "Camera in software power down");
    }
    esp_camera_deinit();
    ESP_LOGI(TAG, "Camera deinitialized");
}