#include "manifest_config_nvs.h"

#include "nvs.h"

#define MANIFEST_NAMESPACE "tecla_manifest"
#define MANIFEST_KEY "applied_v1"

esp_err_t tecla_node_manifest_nvs_load(
    uint32_t firmware_node_id,
    const tecla_wire_v3_capabilities_t *compiled_capabilities,
    tecla_wire_v3_manifest_config_t *configuration_out, bool *found_out)
{
    if (firmware_node_id == 0U || compiled_capabilities == NULL ||
        configuration_out == NULL || found_out == NULL)
        return ESP_ERR_INVALID_ARG;
    *found_out = false;
    nvs_handle_t handle;
    esp_err_t err = nvs_open(MANIFEST_NAMESPACE, NVS_READONLY, &handle);
    if (err == ESP_ERR_NVS_NOT_FOUND) return ESP_OK;
    if (err != ESP_OK) return err;

    size_t stored_length = 0U;
    err = nvs_get_blob(handle, MANIFEST_KEY, NULL, &stored_length);
    if (err == ESP_ERR_NVS_NOT_FOUND) {
        nvs_close(handle);
        return ESP_OK;
    }
    if (err != ESP_OK) {
        nvs_close(handle);
        return err;
    }
    uint8_t record[TECLA_NODE_MANIFEST_RECORD_SIZE];
    if (stored_length != sizeof(record)) {
        nvs_close(handle);
        return ESP_ERR_INVALID_SIZE;
    }
    err = nvs_get_blob(handle, MANIFEST_KEY, record, &stored_length);
    nvs_close(handle);
    if (err != ESP_OK) return err;
    const tecla_node_manifest_status_t decoded = tecla_node_manifest_decode_record(
        record, stored_length, firmware_node_id, compiled_capabilities,
        configuration_out);
    if (decoded != TECLA_NODE_MANIFEST_OK) {
        return decoded == TECLA_NODE_MANIFEST_BAD_CHECKSUM
            ? ESP_ERR_INVALID_CRC : ESP_ERR_INVALID_STATE;
    }
    *found_out = true;
    return ESP_OK;
}

esp_err_t tecla_node_manifest_nvs_save(
    uint32_t firmware_node_id,
    const tecla_wire_v3_manifest_config_t *configuration,
    const tecla_wire_v3_capabilities_t *compiled_capabilities)
{
    uint8_t record[TECLA_NODE_MANIFEST_RECORD_SIZE];
    const tecla_node_manifest_status_t encoded = tecla_node_manifest_encode_record(
        configuration, compiled_capabilities, firmware_node_id, record);
    if (encoded != TECLA_NODE_MANIFEST_OK)
        return encoded == TECLA_NODE_MANIFEST_INVALID_ARGUMENT
            ? ESP_ERR_INVALID_ARG : ESP_ERR_INVALID_STATE;

    nvs_handle_t handle;
    esp_err_t err = nvs_open(MANIFEST_NAMESPACE, NVS_READWRITE, &handle);
    if (err != ESP_OK) return err;
    err = nvs_set_blob(handle, MANIFEST_KEY, record, sizeof(record));
    if (err == ESP_OK) err = nvs_commit(handle);
    nvs_close(handle);
    return err;
}
