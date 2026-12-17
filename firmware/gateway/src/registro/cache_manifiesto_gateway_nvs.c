#include "cache_manifiesto_gateway_nvs.h"

#include <stdlib.h>

#include "esp_log.h"
#include "nvs.h"

static const char *TAG = "gw_manifest_nvs";

#define MANIFEST_CACHE_NVS_NAMESPACE "gw_manifest"
#define MANIFEST_CACHE_NVS_KEY "lkg_v1"

esp_err_t tecla_gateway_manifest_cache_nvs_load(
    uint32_t gateway_id, tecla_gateway_manifest_cache_t *cache,
    bool *found)
{
    if (gateway_id == 0U || cache == NULL || found == NULL)
        return ESP_ERR_INVALID_ARG;
    *found = false;
    nvs_handle_t handle;
    esp_err_t err = nvs_open(MANIFEST_CACHE_NVS_NAMESPACE, NVS_READONLY, &handle);
    if (err == ESP_ERR_NVS_NOT_FOUND) return ESP_OK;
    if (err != ESP_OK) return err;

    size_t length = 0U;
    err = nvs_get_blob(handle, MANIFEST_CACHE_NVS_KEY, NULL, &length);
    if (err == ESP_ERR_NVS_NOT_FOUND) {
        nvs_close(handle);
        return ESP_OK;
    }
    if (err == ESP_OK && length != TECLA_GATEWAY_MANIFEST_CACHE_SIZE) {
        // Formato anterior (v1, 3060 bytes): se ignora como si no existiera para
        // usar el registro ID/MAC; se reemplaza en la siguiente sincronización.
        ESP_LOGW(TAG, "Copia LKG de formato anterior (%u bytes); se reemplazará al sincronizar",
                 (unsigned)length);
        nvs_close(handle);
        return ESP_OK;
    }
    *found = true;
    if (err != ESP_OK) {
        nvs_close(handle);
        return err;
    }
    uint8_t *encoded = malloc(TECLA_GATEWAY_MANIFEST_CACHE_SIZE);
    if (encoded == NULL) {
        nvs_close(handle);
        return ESP_ERR_NO_MEM;
    }
    err = nvs_get_blob(handle, MANIFEST_CACHE_NVS_KEY, encoded, &length);
    nvs_close(handle);
    if (err != ESP_OK) {
        free(encoded);
        return err;
    }
    const tecla_gateway_manifest_cache_status_t decode_status =
        tecla_gateway_manifest_cache_decode(encoded, length, gateway_id, cache);
    free(encoded);
    if (decode_status == TECLA_GATEWAY_MANIFEST_CACHE_NO_MEMORY)
        return ESP_ERR_NO_MEM;
    if (decode_status != TECLA_GATEWAY_MANIFEST_CACHE_OK) {
        ESP_LOGE(TAG, "Copia LKG rechazada al decodificar (estado %d)", (int)decode_status);
        return ESP_ERR_NVS_INVALID_STATE;
    }
    return ESP_OK;
}

esp_err_t tecla_gateway_manifest_cache_nvs_save(
    uint32_t gateway_id, const tecla_gateway_manifest_cache_t *cache)
{
    uint8_t *encoded = malloc(TECLA_GATEWAY_MANIFEST_CACHE_SIZE);
    if (encoded == NULL) return ESP_ERR_NO_MEM;
    if (tecla_gateway_manifest_cache_encode(cache, gateway_id, encoded) !=
        TECLA_GATEWAY_MANIFEST_CACHE_OK) {
        free(encoded);
        return ESP_ERR_INVALID_ARG;
    }

    nvs_handle_t handle;
    esp_err_t err = nvs_open(MANIFEST_CACHE_NVS_NAMESPACE, NVS_READWRITE, &handle);
    if (err != ESP_OK) {
        free(encoded);
        return err;
    }
    err = nvs_set_blob(handle, MANIFEST_CACHE_NVS_KEY, encoded,
                       TECLA_GATEWAY_MANIFEST_CACHE_SIZE);
    if (err == ESP_OK) err = nvs_commit(handle);
    nvs_close(handle);
    free(encoded);
    return err;
}
