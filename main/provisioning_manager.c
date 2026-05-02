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

static uint8_t s_status_val[16] = "waiting";
static uint16_t s_status_val_len = 7;
static uint16_t s_status_handle = 0;

static const char base64_table[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

static int base64_decode(const char *src, char *dst, int dst_len)
{
    int i = 0, j = 0;
    unsigned char buf[4];
    int len = strlen(src);

    while (i < len) {
        int k;
        for (k = 0; k < 4 && i < len; k++, i++) {
            char *p = strchr(base64_table, src[i]);
            buf[k] = p ? (p - base64_table) : 0;
            if (src[i] == '=') buf[k] = 0;
        }
        if (j < dst_len - 1) dst[j++] = (buf[0] << 2) | (buf[1] >> 4);
        if (j < dst_len - 1) dst[j++] = (buf[1] << 4) | (buf[2] >> 2);
        if (j < dst_len - 1) dst[j++] = (buf[2] << 6) | buf[3];
    }
    dst[j] = '\0';
    return j;
}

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
            // Adiciona aqui:
            ESP_LOGI(TAG, "SSID received len=%d hex:", len);
            for (int i = 0; i < len; i++) {
                ESP_LOGI(TAG, "  s_ssid[%d] = 0x%02x ('%c')", i, (uint8_t)s_ssid[i],
                         (s_ssid[i] >= 32 && s_ssid[i] < 127) ? s_ssid[i] : '.');
            }
            return rc;
        }
    } else if (ble_uuid_cmp(uuid, &gatt_svr_chr_pass_uuid.u) == 0) {
        if (ctxt->op == BLE_GATT_ACCESS_OP_WRITE_CHR) {
            char raw[128] = {0};
            uint16_t len = 0;
            rc = gatt_svr_chr_write(ctxt->om, 0, sizeof(raw) - 1, raw, &len);
            raw[len] = '\0';
            base64_decode(raw, s_password, sizeof(s_password));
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
    else if (ble_uuid_cmp(uuid, &gatt_svr_chr_pass_uuid.u) == 0) {
        if (ctxt->op == BLE_GATT_ACCESS_OP_WRITE_CHR) {
            uint16_t len = 0;
            rc = gatt_svr_chr_write(ctxt->om, 0, sizeof(s_password) - 1, s_password, &len);
            s_password[len] = '\0';
            ESP_LOGI(TAG, "Password received — len: %d value: '%s'", len, s_password);
            xEventGroupSetBits(s_prov_event_group, PROV_DONE_BIT);
            return rc;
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
                .flags      = BLE_GATT_CHR_F_READ,
            },
            { 0 }
        },
    },
    { 0 }
};

static void ble_advertise(void)
{
    // Monta nome com sufixo do MAC: PLANTIA_XXYYZZ
    uint8_t mac[6];
    esp_wifi_get_mac(WIFI_IF_STA, mac);
    char device_name[32];
    snprintf(device_name, sizeof(device_name), "%s_%02X%02X%02X",
             CONFIG_PLANTIA_BLE_PROV_SERVICE_NAME,
             mac[3], mac[4], mac[5]);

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

    nimble_port_init();
    ble_svc_gap_init();
    ble_svc_gatt_init();
    ble_gatts_count_cfg(gatt_svr_svcs);
    ble_gatts_add_svcs(gatt_svr_svcs);
    ble_hs_cfg.sync_cb = ble_on_sync;

    nimble_port_freertos_init(nimble_host_task);

    ESP_LOGI(TAG, "Waiting for Wi-Fi credentials via BLE...");
    xEventGroupWaitBits(s_prov_event_group, PROV_DONE_BIT, pdFALSE, pdTRUE, portMAX_DELAY);

    // Log aqui para ver se s_ssid ainda está intacto
    ESP_LOGI(TAG, "After wait — SSID: '%s' len: %d", s_ssid, (int)strlen(s_ssid));

    // Salva credenciais no NVS
    esp_err_t ret = nvs_manager_set_wifi_credentials(s_ssid, s_password);
    if (ret == ESP_OK) {
        ESP_LOGI(TAG, "Credentials saved — SSID: %s", s_ssid);
        memcpy(s_status_val, "connected", 9);
        s_status_val_len = 9;
    } else {
        memcpy(s_status_val, "failed", 6);
        s_status_val_len = 6;
    }

    // Aguarda app ler o status
    vTaskDelay(pdMS_TO_TICKS(3000));

    nimble_port_stop();
    return ret;
}

void provisioning_manager_deinit(void)
{
    nimble_port_stop();
    nimble_port_deinit();
}