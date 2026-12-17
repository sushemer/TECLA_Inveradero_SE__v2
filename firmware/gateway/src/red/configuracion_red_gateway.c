#include "configuracion_red_gateway.h"

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "url_api_gateway.h"
#include "nvs.h"

#define SETTINGS_NAMESPACE "gw_netcfg"
#define SETTINGS_KEY "settings_v1"
#define SETTINGS_MAGIC UINT32_C(0x544E5747)
#define SETTINGS_VERSION UINT16_C(1)

typedef struct {
    uint32_t magic;
    uint16_t version;
    uint16_t reserved;
    char wifi_ssid[TECLA_GATEWAY_WIFI_SSID_CAPACITY];
    char wifi_password[TECLA_GATEWAY_WIFI_PASSWORD_CAPACITY];
    char api_base_url[TECLA_GATEWAY_API_BASE_URL_CAPACITY];
    uint32_t crc32;
} settings_record_t;

static uint32_t crc32_ieee(const uint8_t *data, size_t length)
{
    uint32_t crc = UINT32_C(0xFFFFFFFF);
    for (size_t i = 0U; i < length; ++i) {
        crc ^= data[i];
        for (uint8_t bit = 0U; bit < 8U; ++bit) {
            const uint32_t mask = (uint32_t)-(int32_t)(crc & 1U);
            crc = (crc >> 1U) ^ (UINT32_C(0xEDB88320) & mask);
        }
    }
    return ~crc;
}

static bool has_terminator(const char *value, size_t capacity)
{
    return value != NULL && memchr(value, '\0', capacity) != NULL;
}

static bool printable_without_control(const char *value, size_t length)
{
    for (size_t i = 0U; i < length; ++i) {
        const unsigned char c = (unsigned char)value[i];
        if (c < 0x20U || c == 0x7FU) return false;
    }
    return true;
}

void tecla_gateway_network_settings_defaults(
    tecla_gateway_network_settings_t *settings,
    const char *wifi_ssid,
    const char *wifi_password,
    const char *api_base_url)
{
    if (settings == NULL) return;
    memset(settings, 0, sizeof(*settings));
    if (wifi_ssid != NULL && strcmp(wifi_ssid, "CAMBIAR_SSID") != 0) {
        (void)snprintf(settings->wifi_ssid, sizeof(settings->wifi_ssid), "%s", wifi_ssid);
        if (settings->wifi_ssid[0] != '\0' && wifi_password != NULL &&
            strcmp(wifi_password, "CAMBIAR_PASSWORD") != 0) {
            (void)snprintf(settings->wifi_password, sizeof(settings->wifi_password), "%s",
                           wifi_password);
        }
    }
    if (api_base_url != NULL) {
        (void)snprintf(settings->api_base_url, sizeof(settings->api_base_url), "%s",
                       api_base_url);
    }
    if (settings->wifi_ssid[0] != '\0' &&
        (strlen(settings->wifi_password) < 8U || strlen(settings->wifi_password) > 63U)) {
        settings->wifi_ssid[0] = '\0';
        settings->wifi_password[0] = '\0';
    }
    if (settings->api_base_url[0] != '\0') {
        char test_url[TECLA_GATEWAY_API_BASE_URL_CAPACITY];
        if (tecla_gateway_api_url_build(settings->api_base_url, "/lecturas",
                                        test_url, sizeof(test_url)) != TECLA_GATEWAY_URL_OK)
            settings->api_base_url[0] = '\0';
    }
}

bool tecla_gateway_network_settings_valid(
    const tecla_gateway_network_settings_t *settings)
{
    if (settings == NULL ||
        !has_terminator(settings->wifi_ssid, sizeof(settings->wifi_ssid)) ||
        !has_terminator(settings->wifi_password, sizeof(settings->wifi_password)) ||
        !has_terminator(settings->api_base_url, sizeof(settings->api_base_url))) return false;

    const size_t ssid_length = strlen(settings->wifi_ssid);
    const size_t password_length = strlen(settings->wifi_password);
    const size_t api_length = strlen(settings->api_base_url);
    if (ssid_length > 32U || password_length > 63U ||
        api_length >= TECLA_GATEWAY_API_BASE_URL_CAPACITY ||
        !printable_without_control(settings->wifi_ssid, ssid_length) ||
        !printable_without_control(settings->wifi_password, password_length) ||
        !printable_without_control(settings->api_base_url, api_length)) return false;

    if (ssid_length == 0U) return password_length == 0U;
    if (password_length != 0U && password_length < 8U) return false;
    if (api_length != 0U) {
        char test_url[TECLA_GATEWAY_API_BASE_URL_CAPACITY];
        if (tecla_gateway_api_url_build(settings->api_base_url, "/lecturas",
                                        test_url, sizeof(test_url)) != TECLA_GATEWAY_URL_OK)
            return false;
    }
    return true;
}

static void settings_to_record(const tecla_gateway_network_settings_t *settings,
                               settings_record_t *record)
{
    memset(record, 0, sizeof(*record));
    record->magic = SETTINGS_MAGIC;
    record->version = SETTINGS_VERSION;
    memcpy(record->wifi_ssid, settings->wifi_ssid, sizeof(record->wifi_ssid));
    memcpy(record->wifi_password, settings->wifi_password, sizeof(record->wifi_password));
    memcpy(record->api_base_url, settings->api_base_url, sizeof(record->api_base_url));
    record->crc32 = crc32_ieee((const uint8_t *)record, offsetof(settings_record_t, crc32));
}

esp_err_t tecla_gateway_network_settings_load(
    tecla_gateway_network_settings_t *settings,
    const tecla_gateway_network_settings_t *defaults,
    bool *loaded_from_nvs)
{
    if (settings == NULL || defaults == NULL || loaded_from_nvs == NULL ||
        !tecla_gateway_network_settings_valid(defaults)) return ESP_ERR_INVALID_ARG;
    *settings = *defaults;
    *loaded_from_nvs = false;

    nvs_handle_t handle;
    esp_err_t err = nvs_open(SETTINGS_NAMESPACE, NVS_READONLY, &handle);
    if (err == ESP_ERR_NVS_NOT_FOUND) return ESP_OK;
    if (err != ESP_OK) return err;

    settings_record_t record;
    size_t record_size = sizeof(record);
    err = nvs_get_blob(handle, SETTINGS_KEY, &record, &record_size);
    nvs_close(handle);
    if (err == ESP_ERR_NVS_NOT_FOUND) return ESP_OK;
    if (err != ESP_OK) return err;
    if (record_size != sizeof(record) || record.magic != SETTINGS_MAGIC ||
        record.version != SETTINGS_VERSION ||
        record.crc32 != crc32_ieee((const uint8_t *)&record,
                                   offsetof(settings_record_t, crc32))) {
        return ESP_ERR_INVALID_CRC;
    }

    tecla_gateway_network_settings_t candidate = {0};
    memcpy(candidate.wifi_ssid, record.wifi_ssid, sizeof(candidate.wifi_ssid));
    memcpy(candidate.wifi_password, record.wifi_password, sizeof(candidate.wifi_password));
    memcpy(candidate.api_base_url, record.api_base_url, sizeof(candidate.api_base_url));
    if (!tecla_gateway_network_settings_valid(&candidate)) return ESP_ERR_INVALID_CRC;
    *settings = candidate;
    *loaded_from_nvs = true;
    return ESP_OK;
}

esp_err_t tecla_gateway_network_settings_save(
    const tecla_gateway_network_settings_t *settings)
{
    if (!tecla_gateway_network_settings_valid(settings)) return ESP_ERR_INVALID_ARG;
    settings_record_t record;
    settings_to_record(settings, &record);

    nvs_handle_t handle;
    esp_err_t err = nvs_open(SETTINGS_NAMESPACE, NVS_READWRITE, &handle);
    if (err != ESP_OK) return err;
    err = nvs_set_blob(handle, SETTINGS_KEY, &record, sizeof(record));
    if (err == ESP_OK) err = nvs_commit(handle);
    nvs_close(handle);
    return err;
}
