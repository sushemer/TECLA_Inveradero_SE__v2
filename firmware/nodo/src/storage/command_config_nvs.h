#ifndef TECLA_NODE_COMMAND_CONFIG_NVS_H
#define TECLA_NODE_COMMAND_CONFIG_NVS_H

#include <stdbool.h>

#include "esp_err.h"
#include "../configuracion/command_config_state.h"

esp_err_t tecla_node_command_state_nvs_load(
    uint32_t firmware_node_id,
    tecla_node_command_state_t *state_out,
    bool *found_out);

esp_err_t tecla_node_command_state_nvs_save(
    uint32_t firmware_node_id,
    const tecla_node_command_state_t *state);

#endif
