#include "stream_manager.h"
#include "camera_manager.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include <string.h>

static const char *TAG = "stream_manager";

#define STREAM_CONTENT_TYPE "multipart/x-mixed-replace;boundary=frame"
#define STREAM_BOUNDARY     "\r\n--frame\r\n"
#define STREAM_PART         "Content-Type: image/jpeg\r\nContent-Length: %u\r\n\r\n"

static httpd_handle_t s_server = NULL;
static char s_ip_addr[16] = {0};
static bool s_client_done = false;

static esp_err_t stream_handler(httpd_req_t *req)
{
    camera_fb_t *fb = NULL;
    esp_err_t res = ESP_OK;
    char part_buf[64];

    res = httpd_resp_set_type(req, STREAM_CONTENT_TYPE);
    if (res != ESP_OK) return res;

    httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");

    while (true) {
        fb = camera_manager_capture();
        if (!fb) {
            ESP_LOGE(TAG, "Camera capture failed");
            res = ESP_FAIL;
            break;
        }

        // Envia boundary
        res = httpd_resp_send_chunk(req, STREAM_BOUNDARY, strlen(STREAM_BOUNDARY));
        if (res != ESP_OK) {
            camera_manager_return_fb(fb);
            break;
        }

        // Envia header da parte
        size_t hlen = snprintf(part_buf, sizeof(part_buf), STREAM_PART, fb->len);
        res = httpd_resp_send_chunk(req, part_buf, hlen);
        if (res != ESP_OK) {
            camera_manager_return_fb(fb);
            break;
        }

        // Envia o JPEG
        res = httpd_resp_send_chunk(req, (const char *)fb->buf, fb->len);
        camera_manager_return_fb(fb);
        if (res != ESP_OK) break;
    }

    return res;
}

static esp_err_t snapshot_handler(httpd_req_t *req)
{
    ESP_LOGI(TAG, "Snapshot request received");
    camera_fb_t *fb = camera_manager_capture();
    if (!fb) {
        httpd_resp_send_500(req);
        return ESP_FAIL;
    }

    httpd_resp_set_type(req, "image/jpeg");
    httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
    httpd_resp_set_hdr(req, "Cache-Control", "no-cache");
    esp_err_t res = httpd_resp_send(req, (const char *)fb->buf, fb->len);
    camera_manager_return_fb(fb);
    return res;
}

static esp_err_t index_handler(httpd_req_t *req)
{
    char html[512];
    snprintf(html, sizeof(html),
        "<html><body style='margin:0;padding:0;background:#000;width:100vw;height:100vh;overflow:hidden'>"
        "<img id='i' style='width:100%%;height:100%%;object-fit:cover'/>"
        "<script>"
        "var i=document.getElementById('i');"
        "function r(){"
        "i.src='http://%s/snapshot?t='+Date.now();"
        "i.onload=function(){setTimeout(r,500)};"
        "i.onerror=function(){setTimeout(r,1000);};"
        "}"
        "r();"
        "</script></body></html>",
        s_ip_addr
    );

    httpd_resp_set_type(req, "text/html");
    httpd_resp_send(req, html, strlen(html));
    return ESP_OK;
}

static esp_err_t done_handler(httpd_req_t *req)
{
    ESP_LOGI(TAG, "Cliente confirmou posicionamento");
    s_client_done = true;
    httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
    httpd_resp_sendstr(req, "ok");
    return ESP_OK;
}

esp_err_t stream_manager_start(const char *ip)
{
    strncpy(s_ip_addr, ip, sizeof(s_ip_addr) - 1);

    // Inicia HTTP server
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.server_port = 80;
    config.max_open_sockets = 5;
    config.lru_purge_enable = true;
    config.recv_wait_timeout = 10;  
    config.send_wait_timeout = 10;

    if (httpd_start(&s_server, &config) != ESP_OK) {
        ESP_LOGE(TAG, "Failed to start HTTP server");
        return ESP_FAIL;
    }

    httpd_uri_t stream_uri = {
        .uri      = "/stream",
        .method   = HTTP_GET,
        .handler  = stream_handler,
        .user_ctx = NULL,
    };
    httpd_register_uri_handler(s_server, &stream_uri);

    httpd_uri_t snapshot_uri = {
        .uri      = "/snapshot",
        .method   = HTTP_GET,
        .handler  = snapshot_handler,
        .user_ctx = NULL,
    };

    httpd_register_uri_handler(s_server, &snapshot_uri);

    httpd_uri_t index_uri = {
        .uri      = "/",
        .method   = HTTP_GET,
        .handler  = index_handler,
        .user_ctx = NULL,
    };
    httpd_register_uri_handler(s_server, &index_uri);

    ESP_LOGI(TAG, "Servidor HTTP iniciado — http://%s/", s_ip_addr);

    httpd_uri_t done_uri = {
        .uri      = "/done",
        .method   = HTTP_GET,
        .handler  = done_handler,
        .user_ctx = NULL,
    };
    httpd_register_uri_handler(s_server, &done_uri);

    return ESP_OK;
}

void stream_manager_stop(void)
{
    if (s_server) {
        httpd_stop(s_server);
        s_server = NULL;
    }
}



bool stream_manager_client_done(void) {
    return s_client_done;
}