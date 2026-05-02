#pragma once

#include "esp_err.h"
#include "esp_camera.h"

esp_err_t upload_manager_send(camera_fb_t *fb);