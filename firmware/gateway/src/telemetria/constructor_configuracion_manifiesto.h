#ifndef TECLA_GATEWAY_MANIFEST_CONFIG_BUILDER_H
#define TECLA_GATEWAY_MANIFEST_CONFIG_BUILDER_H

#include <stdint.h>

#include "puente_telemetria.h"

typedef struct {
    uint8_t slot_code;
    uint8_t administrative_state;
} tecla_gateway_manifest_slot_view_t;

typedef struct {
    uint32_t sample_interval_seconds;
    uint32_t management_poll_interval_seconds;
    uint8_t administrative_state;
    uint8_t slot_count;
    tecla_gateway_manifest_slot_view_t slots[TECLA_WIRE_V3_MAX_SLOTS];
} tecla_gateway_manifest_node_view_t;

typedef enum {
    TECLA_GATEWAY_MANIFEST_CONFIG_OK = 0,
    TECLA_GATEWAY_MANIFEST_CONFIG_INVALID_ARGUMENT,
    TECLA_GATEWAY_MANIFEST_CONFIG_INVALID_INTERVAL,
    TECLA_GATEWAY_MANIFEST_CONFIG_UNKNOWN_STATE,
    TECLA_GATEWAY_MANIFEST_CONFIG_DUPLICATE_SLOT,
    TECLA_GATEWAY_MANIFEST_CONFIG_UNSUPPORTED_SLOT,
    TECLA_GATEWAY_MANIFEST_CONFIG_INVALID_HASH
} tecla_gateway_manifest_config_status_t;

tecla_gateway_manifest_config_status_t tecla_gateway_manifest_config_build(
    const tecla_gateway_manifest_node_view_t *node,
    const uint8_t manifest_revision[32], const uint8_t assignment_revision[32],
    tecla_wire_v3_manifest_config_t *configuration_out);

bool tecla_gateway_manifest_config_has_enabled_slots(
    const tecla_wire_v3_manifest_config_t *configuration);

#endif
