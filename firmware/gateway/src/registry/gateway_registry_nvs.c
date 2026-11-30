#include "gateway_registry_nvs.h"

#include <string.h>

#include "nvs.h"

#define REGISTRY_NVS_NAMESPACE "gw_registry"
#define REGISTRY_NVS_KEY "bindings_v1"

esp_err_t tecla_gateway_registry_nvs_load(tecla_gateway_registry_snapshot_t *snapshot,
                                         bool *found)
{
    if (snapshot == NULL || found == NULL) return ESP_ERR_INVALID_ARG;
    *found = false;
    nvs_handle_t handle;
    esp_err_t err = nvs_open(REGISTRY_NVS_NAMESPACE, NVS_READONLY, &handle);
    if (err == ESP_ERR_NVS_NOT_FOUND) return ESP_OK;
    if (err != ESP_OK) return err;
    uint8_t encoded[TECLA_GATEWAY_REGISTRY_SNAPSHOT_SIZE];
    size_t length = sizeof(encoded);
    err = nvs_get_blob(handle, REGISTRY_NVS_KEY, encoded, &length);
    nvs_close(handle);
    if (err == ESP_ERR_NVS_NOT_FOUND) return ESP_OK;
    if (err != ESP_OK) return err;
    const tecla_gateway_registry_status_t decode =
        tecla_gateway_registry_decode(encoded, length, snapshot);
    if (decode != TECLA_GATEWAY_REGISTRY_OK) return ESP_ERR_NVS_INVALID_STATE;
    *found = true;
    return ESP_OK;
}

esp_err_t tecla_gateway_registry_nvs_save(const tecla_gateway_registry_snapshot_t *snapshot)
{
    if (snapshot == NULL) return ESP_ERR_INVALID_ARG;
    uint8_t encoded[TECLA_GATEWAY_REGISTRY_SNAPSHOT_SIZE];
    if (tecla_gateway_registry_encode(snapshot, encoded) != TECLA_GATEWAY_REGISTRY_OK)
        return ESP_ERR_INVALID_ARG;
    nvs_handle_t handle;
    esp_err_t err = nvs_open(REGISTRY_NVS_NAMESPACE, NVS_READWRITE, &handle);
    if (err != ESP_OK) return err;
    err = nvs_set_blob(handle, REGISTRY_NVS_KEY, encoded, sizeof(encoded));
    if (err == ESP_OK) err = nvs_commit(handle);
    nvs_close(handle);
    return err;
}
