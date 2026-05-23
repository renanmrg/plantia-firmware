#pragma once

#include "esp_err.h"
#include "esp_camera.h"

esp_err_t camera_manager_init(void);
camera_fb_t *camera_manager_capture(void);
void camera_manager_return_fb(camera_fb_t *fb);
void camera_manager_deinit(void);