#ifndef TECLA_NODE_MANIFEST_CONFIG_NVS_H
#define TECLA_NODE_MANIFEST_CONFIG_NVS_H

#include <stdbool.h>

#include "esp_err.h"
#include "../configuracion/manifest_config_state.h"

esp_err_t tecla_node_manifest_nvs_load(
    uint32_t firmware_node_id,
    const tecla_wire_v3_capabilities_t *compiled_capabilities,
    tecla_wire_v3_manifest_config_t *configuration_out, bool *found_out);

esp_err_t tecla_node_manifest_nvs_save(
    uint32_t firmware_node_id,
    const tecla_wire_v3_manifest_config_t *configuration,
    const tecla_wire_v3_capabilities_t *compiled_capabilities);

#endif
