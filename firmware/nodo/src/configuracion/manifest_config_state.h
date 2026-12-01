#ifndef TECLA_NODE_MANIFEST_CONFIG_STATE_H
#define TECLA_NODE_MANIFEST_CONFIG_STATE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "configuracion_remota.h"
#include "tecla_wire_v3.h"

#define TECLA_NODE_MANIFEST_RECORD_SIZE 109U
#define TECLA_NODE_MANIFEST_RECORD_VERSION 2U

typedef enum {
    TECLA_NODE_MANIFEST_OK = 0,
    TECLA_NODE_MANIFEST_INVALID_ARGUMENT,
    TECLA_NODE_MANIFEST_INVALID_CONFIG,
    TECLA_NODE_MANIFEST_UNSUPPORTED_CAPABILITY,
    TECLA_NODE_MANIFEST_BAD_FORMAT,
    TECLA_NODE_MANIFEST_BAD_VERSION,
    TECLA_NODE_MANIFEST_BAD_CHECKSUM,
    TECLA_NODE_MANIFEST_IDENTITY_MISMATCH
} tecla_node_manifest_status_t;

tecla_node_manifest_status_t tecla_node_manifest_validate(
    const tecla_wire_v3_manifest_config_t *configuration,
    const tecla_wire_v3_capabilities_t *compiled_capabilities);

bool tecla_node_manifest_config_equal(
    const tecla_wire_v3_manifest_config_t *left,
    const tecla_wire_v3_manifest_config_t *right);

tecla_node_manifest_status_t tecla_node_manifest_encode_record(
    const tecla_wire_v3_manifest_config_t *configuration,
    const tecla_wire_v3_capabilities_t *compiled_capabilities,
    uint32_t firmware_node_id,
    uint8_t record[TECLA_NODE_MANIFEST_RECORD_SIZE]);

tecla_node_manifest_status_t tecla_node_manifest_decode_record(
    const uint8_t *record, size_t record_length,
    uint32_t firmware_node_id,
    const tecla_wire_v3_capabilities_t *compiled_capabilities,
    tecla_wire_v3_manifest_config_t *configuration_out);

tecla_node_manifest_status_t tecla_node_manifest_apply_runtime(
    const tecla_wire_v3_manifest_config_t *configuration,
    const tecla_wire_v3_capabilities_t *compiled_capabilities,
    tecla_configuracion_nodo_t *runtime_configuration);

const char *tecla_node_manifest_status_name(tecla_node_manifest_status_t status);

#endif
