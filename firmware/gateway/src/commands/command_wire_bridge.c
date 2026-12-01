#include "command_wire_bridge.h"

#include <string.h>

static bool bytes_nonzero(const uint8_t *bytes, size_t length)
{
    uint8_t combined = 0U;
    for (size_t i = 0U; i < length; ++i) combined |= bytes[i];
    return combined != 0U;
}

bool tecla_gateway_command_wire_ack_to_queue(
    const tecla_gateway_command_t *command,
    const tecla_wire_v3_header_t *header,
    const tecla_wire_v3_command_ack_t *wire_ack,
    tecla_gateway_command_ack_t *queue_ack_out)
{
    if (command == NULL || header == NULL || wire_ack == NULL ||
        queue_ack_out == NULL || header->type != TECLA_WIRE_V3_COMMAND_ACK ||
        header->firmware_node_id == 0U || header->seq == 0U ||
        header->seq == UINT32_MAX ||
        !bytes_nonzero(header->boot_id, sizeof(header->boot_id)) ||
        command->firmware_node_id != header->firmware_node_id ||
        command->firmware_node_id == 0U ||
        !bytes_nonzero(command->command_id, sizeof(command->command_id)) ||
        memcmp(command->command_id, wire_ack->command_id,
               sizeof(command->command_id)) != 0 ||
        command->config_revision_expected !=
            wire_ack->command_config_revision_expected ||
        command->config_revision_target !=
            wire_ack->command_config_revision_target) return false;

    tecla_gateway_command_state_t state;
    switch (wire_ack->stage) {
    case 1U: /* RECEIVED_NODE: no configuration is claimed as applied yet. */
        if (wire_ack->command_config_revision_applied != 0U) return false;
        state = TECLA_GATEWAY_CMD_RECEIVED_NODE;
        break;
    case 2U: /* APPLIED: target revision must match exactly. */
        if (wire_ack->command_config_revision_applied !=
            command->config_revision_target) return false;
        state = TECLA_GATEWAY_CMD_APPLIED;
        break;
    case 3U: /* REJECTED is terminal; queue enforces lifecycle and correlation. */
        state = TECLA_GATEWAY_CMD_REJECTED;
        break;
    default:
        return false;
    }

    memset(queue_ack_out, 0, sizeof(*queue_ack_out));
    memcpy(queue_ack_out->command_id, wire_ack->command_id,
           sizeof(queue_ack_out->command_id));
    queue_ack_out->firmware_node_id = header->firmware_node_id;
    queue_ack_out->config_revision_expected =
        wire_ack->command_config_revision_expected;
    memcpy(queue_ack_out->node_boot_id, header->boot_id,
           sizeof(queue_ack_out->node_boot_id));
    queue_ack_out->node_sequence = header->seq;
    queue_ack_out->state = state;
    queue_ack_out->result_code = wire_ack->reason;
    queue_ack_out->config_revision_applied =
        wire_ack->command_config_revision_applied;
    return true;
}
