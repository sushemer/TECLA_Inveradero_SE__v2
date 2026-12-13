#include "node_radio_channel_nvs.h"

#include "nvs.h"

#define RADIO_CHANNEL_NAMESPACE "tecla_radio"
#define RADIO_CHANNEL_KEY "espnow_ch_v1"

static bool valid_channel(uint8_t channel)
{
    return channel >= 1U && channel <= 14U;
}

esp_err_t tecla_node_radio_channel_nvs_load(uint8_t *channel, bool *found)
{
    if (channel == NULL || found == NULL) return ESP_ERR_INVALID_ARG;
    *found = false;

    nvs_handle_t handle;
    esp_err_t err = nvs_open(RADIO_CHANNEL_NAMESPACE, NVS_READONLY, &handle);
    if (err == ESP_ERR_NVS_NOT_FOUND) return ESP_OK;
    if (err != ESP_OK) return err;

    uint8_t stored = 0U;
    err = nvs_get_u8(handle, RADIO_CHANNEL_KEY, &stored);
    nvs_close(handle);
    if (err == ESP_ERR_NVS_NOT_FOUND) return ESP_OK;
    if (err != ESP_OK) return err;
    if (!valid_channel(stored)) return ESP_ERR_INVALID_STATE;

    *channel = stored;
    *found = true;
    return ESP_OK;
}

esp_err_t tecla_node_radio_channel_nvs_save(uint8_t channel)
{
    if (!valid_channel(channel)) return ESP_ERR_INVALID_ARG;

    nvs_handle_t handle;
    esp_err_t err = nvs_open(RADIO_CHANNEL_NAMESPACE, NVS_READWRITE, &handle);
    if (err != ESP_OK) return err;

    uint8_t stored = 0U;
    const esp_err_t read_err = nvs_get_u8(handle, RADIO_CHANNEL_KEY, &stored);
    if (read_err == ESP_OK && stored == channel) {
        nvs_close(handle);
        return ESP_OK;
    }
    if (read_err != ESP_OK && read_err != ESP_ERR_NVS_NOT_FOUND) {
        nvs_close(handle);
        return read_err;
    }

    err = nvs_set_u8(handle, RADIO_CHANNEL_KEY, channel);
    if (err == ESP_OK) err = nvs_commit(handle);
    nvs_close(handle);
    return err;
}
