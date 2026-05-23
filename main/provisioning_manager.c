#include "provisioning_manager.h"
#include "nvs_manager.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"
#include <string.h>
#include <stdlib.h>
#include "esp_wifi.h"
#include "wifi_manager.h"
#include "stream_manager.h"
#include "esp_netif.h"

static const char *TAG = "provisioning_manager";

#define PROV_DONE_BIT BIT0

static EventGroupHandle_t s_prov_event_group;
static char s_ssid[64]     = {0};
static char s_password[64] = {0};

// UUIDs — devem bater com o app React Native
// Service:  12345678-1234-1234-1234-123456789abc
// SSID:     12345678-1234-1234-1234-123456789001
// Password: 12345678-1234-1234-1234-123456789002
// Status:   12345678-1234-1234-1234-123456789003

static const ble_uuid128_t gatt_svr_svc_uuid =
    BLE_UUID128_INIT(0xab, 0x9c, 0x78, 0x56, 0x34, 0x12, 0x34, 0x12,
                     0x34, 0x12, 0x34, 0x12, 0x78, 0x56, 0x34, 0x12);

static const ble_uuid128_t gatt_svr_chr_ssid_uuid =
    BLE_UUID128_INIT(0x01, 0x90, 0x34, 0x12, 0x34, 0x12, 0x34, 0x12,
                     0x34, 0x12, 0x34, 0x12, 0x78, 0x56, 0x34, 0x12);

static const ble_uuid128_t gatt_svr_chr_pass_uuid =
    BLE_UUID128_INIT(0x02, 0x90, 0x34, 0x12, 0x34, 0x12, 0x34, 0x12,
                     0x34, 0x12, 0x34, 0x12, 0x78, 0x56, 0x34, 0x12);

static const ble_uuid128_t gatt_svr_chr_status_uuid =
    BLE_UUID128_INIT(0x03, 0x90, 0x34, 0x12, 0x34, 0x12, 0x34, 0x12,
                     0x34, 0x12, 0x34, 0x12, 0x78, 0x56, 0x34, 0x12);

static const ble_uuid128_t gatt_svr_chr_serial_uuid =
    BLE_UUID128_INIT(0x04, 0x90, 0x34, 0x12, 0x34, 0x12, 0x34, 0x12,
                     0x34, 0x12, 0x34, 0x12, 0x78, 0x56, 0x34, 0x12);

static const ble_uuid128_t gatt_svr_chr_ip_uuid =
    BLE_UUID128_INIT(0x05, 0x90, 0x34, 0x12, 0x34, 0x12, 0x34, 0x12,
                     0x34, 0x12, 0x34, 0x12, 0x78, 0x56, 0x34, 0x12);

static char s_serial[13] = {0};
static char s_ip[16] = {0};

static uint8_t s_status_val[16] = "waiting";
static uint16_t s_status_val_len = 7;
static uint16_t s_status_handle = 0;

static int gatt_svr_chr_write(struct os_mbuf *om, uint16_t min_len,
                               uint16_t max_len, char *dst, uint16_t *len)
{
    uint16_t om_len = OS_MBUF_PKTLEN(om);
    if (om_len < min_len || om_len > max_len) {
        return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
    }

    // Copia byte a byte diretamente do mbuf
    uint16_t copied = 0;
    struct os_mbuf *tmp = om;
    while (tmp != NULL && copied < max_len) {
        uint16_t chunk = tmp->om_len;
        if (copied + chunk > max_len) chunk = max_len - copied;
        memcpy(dst + copied, tmp->om_data, chunk);
        copied += chunk;
        tmp = SLIST_NEXT(tmp, om_next);
    }
    dst[copied] = '\0';
    *len = copied;
    return 0;
}

static int gatt_svr_chr_access(uint16_t conn_handle, uint16_t attr_handle,
                                struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    const ble_uuid_t *uuid = ctxt->chr->uuid;
    int rc;

    if (ble_uuid_cmp(uuid, &gatt_svr_chr_ssid_uuid.u) == 0) {
        if (ctxt->op == BLE_GATT_ACCESS_OP_WRITE_CHR) {
            uint16_t len = 0;
            rc = gatt_svr_chr_write(ctxt->om, 1, sizeof(s_ssid) - 1, s_ssid, &len);
            s_ssid[len] = '\0';
            ESP_LOGI(TAG, "SSID received: %s", s_ssid);
            return rc;
        }
    } else if (ble_uuid_cmp(uuid, &gatt_svr_chr_pass_uuid.u) == 0) {
        if (ctxt->op == BLE_GATT_ACCESS_OP_WRITE_CHR) {
            uint16_t len = 0;
            rc = gatt_svr_chr_write(ctxt->om, 0, sizeof(s_password) - 1, s_password, &len);
            s_password[len] = '\0';
            ESP_LOGI(TAG, "Password received — len: %d", (int)strlen(s_password));
            xEventGroupSetBits(s_prov_event_group, PROV_DONE_BIT);
            return rc;
        }
    } else if (ble_uuid_cmp(uuid, &gatt_svr_chr_status_uuid.u) == 0) {
        if (ctxt->op == BLE_GATT_ACCESS_OP_READ_CHR) {
            rc = os_mbuf_append(ctxt->om, s_status_val, s_status_val_len);
            return rc == 0 ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
        }
    }
    else if (ble_uuid_cmp(uuid, &gatt_svr_chr_serial_uuid.u) == 0) {
        if (ctxt->op == BLE_GATT_ACCESS_OP_READ_CHR) {
            rc = os_mbuf_append(ctxt->om, s_serial, strlen(s_serial));
            return rc == 0 ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
        }
    }
    else if (ble_uuid_cmp(uuid, &gatt_svr_chr_status_uuid.u) == 0) {
        if (ctxt->op == BLE_GATT_ACCESS_OP_READ_CHR) {
            rc = os_mbuf_append(ctxt->om, s_status_val, s_status_val_len);
            return rc == 0 ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
        }
        if (ctxt->op == BLE_GATT_ACCESS_OP_WRITE_CHR) {
            uint16_t len = 0;
            rc = gatt_svr_chr_write(ctxt->om, 1, sizeof(s_status_val) - 1,
                                    (char *)s_status_val, &len);
            s_status_val_len = len;
            ESP_LOGI(TAG, "Status written by app: %.*s", len, s_status_val);
            return rc;
        }
    }
    else if (ble_uuid_cmp(uuid, &gatt_svr_chr_ip_uuid.u) == 0) {
        if (ctxt->op == BLE_GATT_ACCESS_OP_READ_CHR) {
            rc = os_mbuf_append(ctxt->om, s_ip, strlen(s_ip));
            return rc == 0 ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
        }
    }
    return BLE_ATT_ERR_UNLIKELY;
}

static const struct ble_gatt_svc_def gatt_svr_svcs[] = {
    {
        .type = BLE_GATT_SVC_TYPE_PRIMARY,
        .uuid = &gatt_svr_svc_uuid.u,
        .characteristics = (struct ble_gatt_chr_def[]) {
            {
                .uuid       = &gatt_svr_chr_ssid_uuid.u,
                .access_cb  = gatt_svr_chr_access,
                .flags      = BLE_GATT_CHR_F_WRITE,
            },
            {
                .uuid       = &gatt_svr_chr_pass_uuid.u,
                .access_cb  = gatt_svr_chr_access,
                .flags      = BLE_GATT_CHR_F_WRITE,
            },
            {
                .uuid       = &gatt_svr_chr_status_uuid.u,
                .access_cb  = gatt_svr_chr_access,
                .val_handle = &s_status_handle,
                .flags      = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_WRITE,
            },
            {
                .uuid      = &gatt_svr_chr_serial_uuid.u,
                .access_cb = gatt_svr_chr_access,
                .flags     = BLE_GATT_CHR_F_READ,
            },
            {
                .uuid      = &gatt_svr_chr_ip_uuid.u,
                .access_cb = gatt_svr_chr_access,
                .flags     = BLE_GATT_CHR_F_READ,
            },
            { 0 }
        },
    },
    { 0 }
};

static void ble_advertise(void)
{
    // Monta nome com sufixo do MAC: PLANTIA_XXYYZZ
    char device_name[32];
    snprintf(device_name, sizeof(device_name), "%s_%02X%02X%02X",
             CONFIG_PLANTIA_BLE_PROV_SERVICE_NAME,
             // Últimos 3 bytes do serial já preenchido
             (uint8_t)strtol((char[]){s_serial[6],s_serial[7],0}, NULL, 16),
             (uint8_t)strtol((char[]){s_serial[8],s_serial[9],0}, NULL, 16),
             (uint8_t)strtol((char[]){s_serial[10],s_serial[11],0}, NULL, 16));
    ble_svc_gap_device_name_set(device_name);

    struct ble_gap_adv_params adv_params = {0};
    struct ble_hs_adv_fields fields = {0};

    fields.flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP;
    fields.name = (uint8_t *)device_name;
    fields.name_len = strlen(device_name);
    fields.name_is_complete = 1;

    ble_gap_adv_set_fields(&fields);
    adv_params.conn_mode = BLE_GAP_CONN_MODE_UND;
    adv_params.disc_mode = BLE_GAP_DISC_MODE_GEN;
    ble_gap_adv_start(BLE_OWN_ADDR_PUBLIC, NULL, BLE_HS_FOREVER, &adv_params, NULL, NULL);
    ESP_LOGI(TAG, "BLE advertising as: %s", device_name);
}

static void ble_on_sync(void)
{
    ble_hs_util_ensure_addr(0);
    ble_advertise();
}

static void nimble_host_task(void *param)
{
    nimble_port_run();
    nimble_port_freertos_deinit();
}

bool provisioning_manager_is_provisioned(void)
{
    char ssid[64], pass[64];
    return nvs_manager_get_wifi_credentials(ssid, sizeof(ssid), pass, sizeof(pass)) == ESP_OK;
}

esp_err_t provisioning_manager_start(void)
{
    s_prov_event_group = xEventGroupCreate();

    uint8_t mac[6];
    esp_wifi_get_mac(WIFI_IF_STA, mac);
    snprintf(s_serial, sizeof(s_serial), "%02x%02x%02x%02x%02x%02x",
             mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);

    nimble_port_init();
    ble_svc_gap_init();
    ble_svc_gatt_init();
    ble_gatts_count_cfg(gatt_svr_svcs);
    ble_gatts_add_svcs(gatt_svr_svcs);
    ble_hs_cfg.sync_cb = ble_on_sync;
    nimble_port_freertos_init(nimble_host_task);

    while (1) {
        // Reseta status e aguarda novas credenciais via BLE
        memcpy(s_status_val, "waiting", 7);
        s_status_val_len = 7;
        s_ssid[0] = '\0';
        s_password[0] = '\0';
        xEventGroupClearBits(s_prov_event_group, PROV_DONE_BIT);

        ESP_LOGI(TAG, "Waiting for Wi-Fi credentials via BLE...");
        xEventGroupWaitBits(s_prov_event_group, PROV_DONE_BIT, pdFALSE, pdTRUE, portMAX_DELAY);

        ESP_LOGI(TAG, "After wait — SSID: '%s' len: %d", s_ssid, (int)strlen(s_ssid));
        ESP_LOGI(TAG, "Testing Wi-Fi credentials...");

        esp_err_t wifi_ret = wifi_manager_connect(s_ssid, s_password);

        if (wifi_ret == ESP_OK) {
            // Grava credenciais PRIMEIRO
            nvs_manager_set_wifi_credentials(s_ssid, s_password);
            ESP_LOGI(TAG, "Credentials saved — SSID: %s", s_ssid);

            // Pega o IP local ← ADICIONAR AQUI
            esp_netif_t *netif = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
            if (netif) {
                esp_netif_ip_info_t ip_info;
                if (esp_netif_get_ip_info(netif, &ip_info) == ESP_OK) {
                    snprintf(s_ip, sizeof(s_ip), IPSTR, IP2STR(&ip_info.ip));
                    ESP_LOGI(TAG, "IP: %s", s_ip);
                }
            }

            // Sobe o stream com o IP correto
            stream_manager_start(s_ip);
            memcpy(s_status_val, "connected", 9);
            s_status_val_len = 9;

            // Aguarda confirmação
            TickType_t start = xTaskGetTickCount();
            while (xTaskGetTickCount() - start < pdMS_TO_TICKS(300000)) {
                if (stream_manager_client_done()) {
                    ESP_LOGI(TAG, "Posicionamento confirmado");
                    break;
                }
                vTaskDelay(pdMS_TO_TICKS(500));
            }

            stream_manager_stop();
            vTaskDelay(pdMS_TO_TICKS(1000));
            break;
        }
        else {
            // Falhou — sinaliza e volta ao início do loop para nova tentativa
            ESP_LOGW(TAG, "Wi-Fi connection failed — waiting for new credentials");
            memcpy(s_status_val, "failed", 6);
            s_status_val_len = 6;
            // Aguarda app ler o status antes de resetar
            vTaskDelay(pdMS_TO_TICKS(3000));
            // Continua o loop — BLE ainda ativo
        }
    }

    nimble_port_stop();
    return ESP_OK;
}

void provisioning_manager_deinit(void)
{
    nimble_port_stop();
    nimble_port_deinit();
}