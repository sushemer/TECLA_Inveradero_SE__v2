#ifndef TECLA_NODE_COMMAND_CONFIG_STATE_H
#define TECLA_NODE_COMMAND_CONFIG_STATE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manifest_config_state.h"

#define TECLA_NODE_COMMAND_STATE_RECORD_SIZE 381U
#define TECLA_NODE_COMMAND_PAYLOAD_PADDED_SIZE 120U

typedef struct {
    uint32_t applied_revision;
    bool last_applied_present;
    tecla_wire_v3_command_config_t last_applied;
    bool last_rejected_present;
    uint8_t last_rejected_reason;
    tecla_wire_v3_command_config_t last_rejected;
    bool pending_present;
    tecla_wire_v3_command_config_t pending;
} tecla_node_command_state_t;

typedef enum {
    TECLA_NODE_COMMAND_NEW = 0,
    TECLA_NODE_COMMAND_RESUME_PENDING,
    TECLA_NODE_COMMAND_ALREADY_APPLIED,
    TECLA_NODE_COMMAND_ALREADY_REJECTED,
    TECLA_NODE_COMMAND_REJECT
} tecla_node_command_decision_t;

enum {
    TECLA_NODE_COMMAND_REASON_MANIFEST_MISMATCH = 4,
    TECLA_NODE_COMMAND_REASON_CONFIG_REVISION_MISMATCH = 6,
    TECLA_NODE_COMMAND_REASON_UNSUPPORTED_SLOT = 7,
    TECLA_NODE_COMMAND_REASON_INVALID_STATE = 10,
    TECLA_NODE_COMMAND_REASON_COMMAND_ID_CONFLICT = 13,
    TECLA_NODE_COMMAND_REASON_PERSISTENCE_FAILURE = 14
};

void tecla_node_command_state_clear(tecla_node_command_state_t *state);

tecla_node_command_decision_t tecla_node_command_decide(
    const tecla_wire_v3_command_config_t *command,
    const tecla_wire_v3_manifest_config_t *manifest,
    const tecla_wire_v3_capabilities_t *compiled_capabilities,
    const tecla_node_command_state_t *state,
    uint8_t *reason_out);

bool tecla_node_command_apply_runtime(
    const tecla_wire_v3_command_config_t *command,
    const tecla_wire_v3_manifest_config_t *manifest,
    const tecla_wire_v3_capabilities_t *compiled_capabilities,
    tecla_configuracion_nodo_t *runtime_configuration_out);

bool tecla_node_command_set_pending(
    tecla_node_command_state_t *state,
    const tecla_wire_v3_command_config_t *command);

bool tecla_node_command_mark_applied(
    tecla_node_command_state_t *state,
    const tecla_wire_v3_command_config_t *command);

bool tecla_node_command_mark_rejected(
    tecla_node_command_state_t *state,
    const tecla_wire_v3_command_config_t *command,
    uint8_t reason);

bool tecla_node_command_state_encode(
    const tecla_node_command_state_t *state,
    uint32_t firmware_node_id,
    uint8_t record[TECLA_NODE_COMMAND_STATE_RECORD_SIZE]);

bool tecla_node_command_state_decode(
    const uint8_t *record, size_t record_length,
    uint32_t firmware_node_id,
    tecla_node_command_state_t *state_out);

#endif
