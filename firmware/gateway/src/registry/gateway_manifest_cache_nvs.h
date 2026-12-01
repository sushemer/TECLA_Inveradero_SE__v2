#ifndef TECLA_GATEWAY_MANIFEST_CACHE_NVS_H
#define TECLA_GATEWAY_MANIFEST_CACHE_NVS_H

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"
#include "gateway_manifest_cache.h"

/* Call after nvs_flash_init(). `found` remains true for a present but invalid
 * blob so callers can fail closed instead of falling back to stale bindings. */
esp_err_t tecla_gateway_manifest_cache_nvs_load(
    uint32_t gateway_id, tecla_gateway_manifest_cache_t *cache,
    bool *found);
esp_err_t tecla_gateway_manifest_cache_nvs_save(
    uint32_t gateway_id, const tecla_gateway_manifest_cache_t *cache);

#endif
