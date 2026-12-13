#ifndef TECLA_GATEWAY_REGISTRY_NVS_H
#define TECLA_GATEWAY_REGISTRY_NVS_H

#include "esp_err.h"
#include "registro_gateway.h"

esp_err_t tecla_gateway_registry_nvs_load(tecla_gateway_registry_snapshot_t *snapshot,
                                         bool *found);
esp_err_t tecla_gateway_registry_nvs_save(const tecla_gateway_registry_snapshot_t *snapshot);

#endif
