#ifndef TECLA_NODE_GATEWAY_WAKE_NVS_H
#define TECLA_NODE_GATEWAY_WAKE_NVS_H

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"
#ifdef ESP_PLATFORM
#include "sdkconfig.h"
#endif

#ifndef CONFIG_TECLA_NODE_GATEWAY_WAKE_INITIAL_SECONDS
#define TECLA_NODE_GATEWAY_WAKE_INITIAL_SECONDS 600U
#else
#define TECLA_NODE_GATEWAY_WAKE_INITIAL_SECONDS CONFIG_TECLA_NODE_GATEWAY_WAKE_INITIAL_SECONDS
#endif
#define TECLA_NODE_GATEWAY_WAKE_MIN_SECONDS 30U
#define TECLA_NODE_GATEWAY_WAKE_MAX_SECONDS 86400U

esp_err_t tecla_node_gateway_wake_nvs_load(
    uint32_t firmware_node_id, uint32_t *interval_seconds_out, bool *found_out);

esp_err_t tecla_node_gateway_wake_nvs_save(
    uint32_t firmware_node_id, uint32_t interval_seconds);

#endif
