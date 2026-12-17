#include "punto_acceso_gateway.h"

#include <string.h>

#include "nvs.h"

#define AP_NAMESPACE "gw_ap"
#define AP_KEY_SSID "ssid"
#define AP_KEY_PASSWORD "pass"

static bool printable_ascii(const char *value, size_t length)
{
    for (size_t i = 0U; i < length; ++i) {
        const unsigned char c = (unsigned char)value[i];
        if (c < 0x20U || c > 0x7EU) return false;
    }
    return true;
}

bool tecla_gateway_ap_settings_valid(const tecla_gateway_ap_settings_t *settings)
{
    if (settings == NULL ||
        memchr(settings->ssid, '\0', sizeof(settings->ssid)) == NULL ||
        memchr(settings->password, '\0', sizeof(settings->password)) == NULL)
        return false;
    const size_t ssid_length = strlen(settings->ssid);
    const size_t password_length = strlen(settings->password);
    return ssid_length >= 1U && ssid_length <= 32U &&
        password_length >= 8U && password_length <= 63U &&
        printable_ascii(settings->ssid, ssid_length) &&
        printable_ascii(settings->password, password_length);
}

esp_err_t tecla_gateway_ap_settings_load(tecla_gateway_ap_settings_t *settings,
    const char *default_ssid, const char *default_password, bool *custom_out)
{
    if (settings == NULL || default_ssid == NULL || default_password == NULL)
        return ESP_ERR_INVALID_ARG;
    if (custom_out != NULL) *custom_out = false;
    memset(settings, 0, sizeof(*settings));
    strncpy(settings->ssid, default_ssid, sizeof(settings->ssid) - 1U);
    strncpy(settings->password, default_password, sizeof(settings->password) - 1U);

    nvs_handle_t handle;
    esp_err_t err = nvs_open(AP_NAMESPACE, NVS_READONLY, &handle);
    if (err == ESP_ERR_NVS_NOT_FOUND) return ESP_OK;
    if (err != ESP_OK) return err;
    tecla_gateway_ap_settings_t stored = {0};
    size_t ssid_size = sizeof(stored.ssid);
    size_t password_size = sizeof(stored.password);
    err = nvs_get_str(handle, AP_KEY_SSID, stored.ssid, &ssid_size);
    if (err == ESP_OK)
        err = nvs_get_str(handle, AP_KEY_PASSWORD, stored.password, &password_size);
    nvs_close(handle);
    if (err == ESP_ERR_NVS_NOT_FOUND) return ESP_OK;
    if (err != ESP_OK) return err;
    if (!tecla_gateway_ap_settings_valid(&stored)) return ESP_ERR_INVALID_STATE;
    *settings = stored;
    if (custom_out != NULL) *custom_out = true;
    return ESP_OK;
}

esp_err_t tecla_gateway_ap_settings_save(const tecla_gateway_ap_settings_t *settings)
{
    if (!tecla_gateway_ap_settings_valid(settings)) return ESP_ERR_INVALID_ARG;
    nvs_handle_t handle;
    esp_err_t err = nvs_open(AP_NAMESPACE, NVS_READWRITE, &handle);
    if (err != ESP_OK) return err;
    err = nvs_set_str(handle, AP_KEY_SSID, settings->ssid);
    if (err == ESP_OK) err = nvs_set_str(handle, AP_KEY_PASSWORD, settings->password);
    if (err == ESP_OK) err = nvs_commit(handle);
    nvs_close(handle);
    return err;
}

esp_err_t tecla_gateway_ap_settings_erase(void)
{
    nvs_handle_t handle;
    esp_err_t err = nvs_open(AP_NAMESPACE, NVS_READWRITE, &handle);
    if (err == ESP_ERR_NVS_NOT_FOUND) return ESP_OK;
    if (err != ESP_OK) return err;
    err = nvs_erase_all(handle);
    if (err == ESP_OK) err = nvs_commit(handle);
    nvs_close(handle);
    return err;
}
