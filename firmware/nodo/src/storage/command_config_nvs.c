#include "command_config_nvs.h"

#include "nvs.h"

#define COMMAND_NAMESPACE "tecla_cmd_cfg"
#define COMMAND_STATE_KEY "state_v1"

esp_err_t tecla_node_command_state_nvs_load(
    uint32_t firmware_node_id,
    tecla_node_command_state_t *state_out,
    bool *found_out)
{
    if (firmware_node_id == 0U || state_out == NULL || found_out == NULL)
        return ESP_ERR_INVALID_ARG;
    *found_out = false;
    tecla_node_command_state_clear(state_out);
    nvs_handle_t handle;
    esp_err_t err = nvs_open(COMMAND_NAMESPACE, NVS_READONLY, &handle);
    if (err == ESP_ERR_NVS_NOT_FOUND) return ESP_OK;
    if (err != ESP_OK) return err;

    size_t stored_length = 0U;
    err = nvs_get_blob(handle, COMMAND_STATE_KEY, NULL, &stored_length);
    if (err == ESP_ERR_NVS_NOT_FOUND) {
        nvs_close(handle);
        return ESP_OK;
    }
    if (err != ESP_OK) {
        nvs_close(handle);
        return err;
    }
    if (stored_length != TECLA_NODE_COMMAND_STATE_RECORD_SIZE) {
        nvs_close(handle);
        return ESP_ERR_INVALID_SIZE;
    }
    uint8_t record[TECLA_NODE_COMMAND_STATE_RECORD_SIZE];
    err = nvs_get_blob(handle, COMMAND_STATE_KEY, record, &stored_length);
    nvs_close(handle);
    if (err != ESP_OK) return err;
    if (!tecla_node_command_state_decode(record, stored_length,
            firmware_node_id, state_out)) return ESP_ERR_INVALID_CRC;
    *found_out = true;
    return ESP_OK;
}

esp_err_t tecla_node_command_state_nvs_save(
    uint32_t firmware_node_id,
    const tecla_node_command_state_t *state)
{
    if (firmware_node_id == 0U || state == NULL) return ESP_ERR_INVALID_ARG;
    uint8_t record[TECLA_NODE_COMMAND_STATE_RECORD_SIZE];
    if (!tecla_node_command_state_encode(state, firmware_node_id, record))
        return ESP_ERR_INVALID_STATE;
    nvs_handle_t handle;
    esp_err_t err = nvs_open(COMMAND_NAMESPACE, NVS_READWRITE, &handle);
    if (err != ESP_OK) return err;
    err = nvs_set_blob(handle, COMMAND_STATE_KEY, record, sizeof(record));
    if (err == ESP_OK) err = nvs_commit(handle);
    nvs_close(handle);
    return err;
}
