#ifndef TECLA_GATEWAY_MANIFEST_CACHE_NVS_H
#define TECLA_GATEWAY_MANIFEST_CACHE_NVS_H

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"
#include "cache_manifiesto_gateway.h"

// Llamar después de nvs_flash_init(). found sigue en true si hay un bloque
// presente pero inválido, para evitar volver a vínculos antiguos.
esp_err_t tecla_gateway_manifest_cache_nvs_load(
    uint32_t gateway_id, tecla_gateway_manifest_cache_t *cache,
    bool *found);
esp_err_t tecla_gateway_manifest_cache_nvs_save(
    uint32_t gateway_id, const tecla_gateway_manifest_cache_t *cache);

#endif
