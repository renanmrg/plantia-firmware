#pragma once

#include "esp_err.h"
#include "esp_camera.h"

typedef enum {
    UPLOAD_OK      = 0,
    UPLOAD_RETRY   = 1,  // 403, 404 — tenta de novo
    UPLOAD_FAIL    = 2,  // erro de rede
} upload_result_t;

upload_result_t upload_manager_send(camera_fb_t *fb);