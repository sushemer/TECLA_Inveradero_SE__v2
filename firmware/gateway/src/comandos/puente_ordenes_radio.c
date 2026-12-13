#include "puente_ordenes_radio.h"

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
    case 1U: // RECEIVED_NODE: todavía no confirma que la configuración se aplicó.
        if (wire_ack->command_config_revision_applied != 0U) return false;
        state = TECLA_GATEWAY_CMD_RECEIVED_NODE;
        break;
    case 2U: // APPLIED: la revisión aplicada debe coincidir con target.
        if (wire_ack->command_config_revision_applied !=
            command->config_revision_target) return false;
        state = TECLA_GATEWAY_CMD_APPLIED;
        break;
    case 3U: // REJECTED es terminal; la cola valida ciclo y correlación.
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

bool tecla_gateway_command_wire_config_to_queue(
    const tecla_wire_v3_command_config_t *wire_config,
    tecla_gateway_command_t *queue_command_in_out)
{
    if (wire_config == NULL || queue_command_in_out == NULL ||
        queue_command_in_out->firmware_node_id == 0U ||
        queue_command_in_out->config_revision_expected !=
            wire_config->command_config_revision_expected ||
        queue_command_in_out->config_revision_target !=
            wire_config->command_config_revision_target ||
        queue_command_in_out->config_revision_target <=
            queue_command_in_out->config_revision_expected ||
        memcmp(queue_command_in_out->command_id, wire_config->command_id,
               TECLA_GATEWAY_COMMAND_ID_BYTES) != 0) return false;

    static const uint8_t validation_boot_id[16] = {
        0x42U, 0x7AU, 0xD3U, 0x51U, 0xA1U, 0x22U, 0x4CU, 0x19U,
        0x81U, 0x32U, 0x41U, 0x99U, 0x10U, 0x01U, 0x00U, 0x01U
    };
    const tecla_wire_v3_header_t header = {
        .firmware_node_id = queue_command_in_out->firmware_node_id,
        .seq = 1U,
        .type = TECLA_WIRE_V3_COMMAND_CONFIG,
    };
    tecla_wire_v3_header_t valid_header = header;
    memcpy(valid_header.boot_id, validation_boot_id, sizeof(validation_boot_id));
    tecla_wire_v3_message_t message = {0};
    message.command_config = *wire_config;
    uint8_t frame[TECLA_WIRE_V3_MAX_FRAME_SIZE];
    size_t frame_length = 0U;
    if (tecla_wire_v3_encode_typed(&valid_header, &message, frame,
            sizeof(frame), &frame_length) != TECLA_WIRE_V3_OK ||
        frame_length < TECLA_WIRE_V3_HEADER_SIZE) return false;
    const size_t payload_length = frame_length - TECLA_WIRE_V3_HEADER_SIZE;
    if (payload_length > sizeof(queue_command_in_out->payload)) return false;

    memset(queue_command_in_out->payload, 0,
           sizeof(queue_command_in_out->payload));
    memcpy(queue_command_in_out->payload,
           frame + TECLA_WIRE_V3_HEADER_SIZE, payload_length);
    queue_command_in_out->payload_length = (uint16_t)payload_length;
    queue_command_in_out->command_type = TECLA_WIRE_V3_COMMAND_CONFIG;
    return true;
}

bool tecla_gateway_command_wire_config_frame(
    const tecla_gateway_command_t *queue_command,
    const uint8_t node_boot_id[16],
    uint32_t dispatch_seq,
    uint8_t *frame_out,
    size_t frame_capacity,
    size_t *frame_length_out)
{
    if (queue_command == NULL || node_boot_id == NULL || frame_out == NULL ||
        frame_length_out == NULL || queue_command->command_type !=
            TECLA_WIRE_V3_COMMAND_CONFIG ||
        queue_command->payload_length == 0U ||
        queue_command->payload_length > sizeof(queue_command->payload) ||
        queue_command->firmware_node_id == 0U || dispatch_seq == 0U ||
        dispatch_seq == UINT32_MAX ||
        queue_command->config_revision_target <=
            queue_command->config_revision_expected) return false;

    const tecla_wire_v3_header_t header = {
        .firmware_node_id = queue_command->firmware_node_id,
        .seq = dispatch_seq,
        .type = TECLA_WIRE_V3_COMMAND_CONFIG,
    };
    tecla_wire_v3_header_t session_header = header;
    memcpy(session_header.boot_id, node_boot_id, sizeof(session_header.boot_id));
    size_t frame_length = 0U;
    if (tecla_wire_v3_encode(&session_header, queue_command->payload,
            queue_command->payload_length, frame_out, frame_capacity,
            &frame_length) != TECLA_WIRE_V3_OK) return false;

    tecla_wire_v3_header_t decoded_header;
    tecla_wire_v3_message_t decoded_message;
    if (tecla_wire_v3_decode_typed(frame_out, frame_length, &decoded_header,
            &decoded_message) != TECLA_WIRE_V3_OK ||
        decoded_header.firmware_node_id != queue_command->firmware_node_id ||
        decoded_header.seq != dispatch_seq ||
        memcmp(decoded_header.boot_id, node_boot_id, 16U) != 0 ||
        memcmp(decoded_message.command_config.command_id,
               queue_command->command_id, TECLA_GATEWAY_COMMAND_ID_BYTES) != 0 ||
        decoded_message.command_config.command_config_revision_expected !=
            queue_command->config_revision_expected ||
        decoded_message.command_config.command_config_revision_target !=
            queue_command->config_revision_target) return false;

    *frame_length_out = frame_length;
    return true;
}
