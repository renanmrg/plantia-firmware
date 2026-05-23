#include "upload_manager.h"
#include "config.h"
#include "esp_log.h"
#include "esp_http_client.h"
#include "esp_wifi.h"
#include <stdio.h>
#include <string.h>

static const char *TAG = "upload_manager";

// Boundary fixo para o multipart
#define MULTIPART_BOUNDARY "----PlantIABoundary"

upload_result_t upload_manager_send(camera_fb_t *fb)
{
    // Gera o serial
    uint8_t mac[6];
    esp_wifi_get_mac(WIFI_IF_STA, mac);
    char serial[13];
    snprintf(serial, sizeof(serial), "%02x%02x%02x%02x%02x%02x",
             mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);

    // Monta a URL
    char url[128];
    snprintf(url, sizeof(url), "%s%s", CONFIG_PLANTIA_API_BASE_URL, API_UPLOAD_ENDPOINT);

    // Monta o header e footer do multipart
    char part_header[256];
    snprintf(part_header, sizeof(part_header),
             "--%s\r\n"
             "Content-Disposition: form-data; name=\"image\"; filename=\"capture.jpg\"\r\n"
             "Content-Type: image/jpeg\r\n\r\n",
             MULTIPART_BOUNDARY);

    char part_footer[64];
    snprintf(part_footer, sizeof(part_footer), "\r\n--%s--\r\n", MULTIPART_BOUNDARY);

    // Calcula tamanho total do body
    size_t total_len = strlen(part_header) + fb->len + strlen(part_footer);

    // Monta o Content-Type com boundary
    char content_type[64];
    snprintf(content_type, sizeof(content_type),
             "multipart/form-data; boundary=%s", MULTIPART_BOUNDARY);

    esp_http_client_config_t config = {
        .url    = url,
        .method = HTTP_METHOD_POST,
        .timeout_ms = 30000,  // 30 segundos
    };

    esp_http_client_handle_t client = esp_http_client_init(&config);
    esp_http_client_set_header(client, "Content-Type", content_type);
    esp_http_client_set_header(client, "x-device-serial", serial);

    // Abre a conexão e envia manualmente em partes
    esp_err_t ret = esp_http_client_open(client, total_len);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to open HTTP connection: %s", esp_err_to_name(ret));
        goto cleanup;
    }

    // Envia header do multipart
    esp_http_client_write(client, part_header, strlen(part_header));

    // Envia os bytes da imagem
    esp_http_client_write(client, (const char *)fb->buf, fb->len);

    // Envia footer do multipart
    esp_http_client_write(client, part_footer, strlen(part_footer));

    // Lê a resposta
    int content_length = esp_http_client_fetch_headers(client);
    int status = esp_http_client_get_status_code(client);

    // Lê o body da resposta para ver o erro
    char response_body[512] = {0};
    int read_len = (content_length > 0 && content_length < (int)sizeof(response_body))
    ? content_length
    : 0;

    if (read_len > 0) {
        esp_http_client_read(client, response_body, read_len);
        ESP_LOGW(TAG, "Response body: %s", response_body);
    } else if (content_length > 0) {
        // Drena o body para não travar o fechamento da conexão
        char drain[128];
        int remaining = content_length;
        while (remaining > 0) {
            int to_read = remaining < sizeof(drain) ? remaining : sizeof(drain);
            int read = esp_http_client_read(client, drain, to_read);
            if (read <= 0) break;
            remaining -= read;
        }
    }

    if (status == 201) {
        ESP_LOGI(TAG, "Upload OK");
        ret = UPLOAD_OK;
    } else if (status == 403 || status == 404) {
        ESP_LOGW(TAG, "Upload returned HTTP %d — device not linked yet", status);
        ret = UPLOAD_RETRY;
    } else {
        ESP_LOGW(TAG, "Upload returned HTTP %d", status);
        ret = UPLOAD_FAIL;
    }

cleanup:
    esp_http_client_cleanup(client);
    return ret;
}