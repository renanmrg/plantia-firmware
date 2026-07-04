#pragma once

// Versões — fazem parte do build, mudam com o código
#define PLANTIA_FIRMWARE_VERSION    "1.0.0"
#define PLANTIA_HARDWARE_VERSION    "XIAO-ESP32S3-Sense"

// Endpoints da API — sufixos fixos, raramente mudam
#define API_BOOT_ENDPOINT           "/devices/boot"
#define API_UPLOAD_ENDPOINT         "/analyses/upload"

// NVS
#define NVS_NAMESPACE               "plantia"
#define NVS_KEY_WIFI_SSID           "wifi_ssid"
#define NVS_KEY_WIFI_PASS           "wifi_pass"

#define MAX_RETRIES                 3