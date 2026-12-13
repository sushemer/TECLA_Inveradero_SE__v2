#include "command_config_state.h"

#include <string.h>

#include "tecla_wire_v3.h"

#define RECORD_MAGIC_0 'T'
#define RECORD_MAGIC_1 'C'
#define RECORD_MAGIC_2 'M'
#define RECORD_MAGIC_3 'D'
#define RECORD_VERSION 1U
#define RECORD_CRC_OFFSET (TECLA_NODE_COMMAND_STATE_RECORD_SIZE - 4U)
#define LAST_APPLIED_PRESENT_OFFSET 13U
#define LAST_APPLIED_PAYLOAD_OFFSET 14U
#define LAST_REJECTED_PRESENT_OFFSET 134U
#define LAST_REJECTED_REASON_OFFSET 135U
#define LAST_REJECTED_PAYLOAD_OFFSET 136U
#define PENDING_PRESENT_OFFSET 256U
#define PENDING_PAYLOAD_OFFSET 257U

static const uint8_t k_record_boot_id[16] = {
    0x42U, 0x7AU, 0xD3U, 0x51U, 0xA1U, 0x22U, 0x4CU, 0x19U,
    0x81U, 0x32U, 0x41U, 0x99U, 0x10U, 0x01U, 0x00U, 0x01U
};

static uint32_t read_u32_le(const uint8_t *bytes)
{
    return (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8U) |
        ((uint32_t)bytes[2] << 16U) | ((uint32_t)bytes[3] << 24U);
}

static void write_u32_le(uint8_t *bytes, uint32_t value)
{
    bytes[0] = (uint8_t)value;
    bytes[1] = (uint8_t)(value >> 8U);
    bytes[2] = (uint8_t)(value >> 16U);
    bytes[3] = (uint8_t)(value >> 24U);
}

static uint16_t read_u16_le(const uint8_t *bytes)
{
    return (uint16_t)((uint16_t)bytes[0] | ((uint16_t)bytes[1] << 8U));
}

static uint32_t crc32_ieee(const uint8_t *bytes, size_t length)
{
    uint32_t crc = UINT32_C(0xFFFFFFFF);
    for (size_t i = 0U; i < length; ++i) {
        crc ^= bytes[i];
        for (uint8_t bit = 0U; bit < 8U; ++bit)
            crc = (crc >> 1U) ^ ((crc & 1U) != 0U
                ? UINT32_C(0xEDB88320) : 0U);
    }
    return ~crc;
}

static bool uuid_is_rfc4122(const uint8_t uuid[16])
{
    uint8_t combined = 0U;
    for (size_t i = 0U; i < 16U; ++i) combined |= uuid[i];
    return combined != 0U && (uuid[6] >> 4U) >= 1U &&
        (uuid[6] >> 4U) <= 5U && (uuid[8] & 0xC0U) == 0x80U;
}

static bool command_to_padded_payload(
    const tecla_wire_v3_command_config_t *command, uint32_t firmware_node_id,
    uint8_t payload_out[TECLA_NODE_COMMAND_PAYLOAD_PADDED_SIZE])
{
    if (command == NULL || firmware_node_id == 0U || payload_out == NULL)
        return false;
    tecla_wire_v3_header_t header = {
        .firmware_node_id = firmware_node_id,
        .seq = 1U,
        .type = TECLA_WIRE_V3_COMMAND_CONFIG,
    };
    memcpy(header.boot_id, k_record_boot_id, sizeof(header.boot_id));
    tecla_wire_v3_message_t message = {0};
    message.command_config = *command;
    uint8_t frame[TECLA_WIRE_V3_MAX_FRAME_SIZE];
    size_t frame_length = 0U;
    if (tecla_wire_v3_encode_typed(&header, &message, frame, sizeof(frame),
            &frame_length) != TECLA_WIRE_V3_OK ||
        frame_length < TECLA_WIRE_V3_HEADER_SIZE ||
        frame_length - TECLA_WIRE_V3_HEADER_SIZE >
            TECLA_NODE_COMMAND_PAYLOAD_PADDED_SIZE)
        return false;
    memset(payload_out, 0, TECLA_NODE_COMMAND_PAYLOAD_PADDED_SIZE);
    memcpy(payload_out, frame + TECLA_WIRE_V3_HEADER_SIZE,
        frame_length - TECLA_WIRE_V3_HEADER_SIZE);
    return true;
}

static bool padded_payload_to_command(
    const uint8_t payload[TECLA_NODE_COMMAND_PAYLOAD_PADDED_SIZE],
    uint32_t firmware_node_id, tecla_wire_v3_command_config_t *command_out)
{
    if (payload == NULL || firmware_node_id == 0U || command_out == NULL ||
        payload[31] > TECLA_WIRE_V3_MAX_SLOTS)
        return false;
    tecla_wire_v3_command_config_t command = {0};
    memcpy(command.command_id, payload, 16U);
    command.command_config_revision_expected = read_u32_le(payload + 16U);
    command.command_config_revision_target = read_u32_le(payload + 20U);
    command.effective_mode = payload[24];
    command.sample_interval_s = read_u16_le(payload + 25U);
    command.management_poll_interval_s = read_u32_le(payload + 27U);
    command.slot_count = payload[31];
    memcpy(command.manifest_revision, payload + 32U, 32U);
    memcpy(command.assignment_revision, payload + 64U, 32U);
    for (uint8_t i = 0U; i < command.slot_count; ++i) {
        const size_t offset = 96U + (size_t)i * 3U;
        command.slots[i].slot_code = payload[offset];
        command.slots[i].estado_administrativo = payload[offset + 1U];
        command.slots[i].enabled = payload[offset + 2U];
    }
    uint8_t canonical[TECLA_NODE_COMMAND_PAYLOAD_PADDED_SIZE];
    if (!command_to_padded_payload(&command, firmware_node_id, canonical) ||
        memcmp(payload, canonical, sizeof(canonical)) != 0)
        return false;
    *command_out = command;
    return true;
}

static bool command_equal(const tecla_wire_v3_command_config_t *left,
                          const tecla_wire_v3_command_config_t *right)
{
    uint8_t left_payload[TECLA_NODE_COMMAND_PAYLOAD_PADDED_SIZE];
    uint8_t right_payload[TECLA_NODE_COMMAND_PAYLOAD_PADDED_SIZE];
    return left != NULL && right != NULL &&
        command_to_padded_payload(left, 1U, left_payload) &&
        command_to_padded_payload(right, 1U, right_payload) &&
        memcmp(left_payload, right_payload, sizeof(left_payload)) == 0;
}

static bool id_equal(const uint8_t left[16], const uint8_t right[16])
{
    return memcmp(left, right, 16U) == 0;
}

static bool hash_nonzero(const uint8_t hash[32])
{
    uint8_t combined = 0U;
    for (size_t i = 0U; i < 32U; ++i) combined |= hash[i];
    return combined != 0U;
}

static bool command_matches_manifest(
    const tecla_wire_v3_command_config_t *command,
    const tecla_wire_v3_manifest_config_t *manifest)
{
    if (command == NULL || manifest == NULL ||
        command->effective_mode != manifest->effective_mode ||
        command->management_poll_interval_s != manifest->management_poll_interval_s ||
        command->slot_count != manifest->slot_count ||
        memcmp(command->manifest_revision, manifest->manifest_revision, 32U) != 0 ||
        memcmp(command->assignment_revision, manifest->assignment_revision, 32U) != 0)
        return false;
    for (uint8_t i = 0U; i < command->slot_count; ++i) {
        if (command->slots[i].slot_code != manifest->slots[i].slot_code ||
            command->slots[i].estado_administrativo !=
                manifest->slots[i].estado_administrativo ||
            command->slots[i].enabled != manifest->slots[i].enabled)
            return false;
    }
    return true;
}

bool tecla_node_command_apply_runtime(
    const tecla_wire_v3_command_config_t *command,
    const tecla_wire_v3_manifest_config_t *manifest,
    const tecla_wire_v3_capabilities_t *compiled_capabilities,
    tecla_configuracion_nodo_t *runtime_configuration_out)
{
    if (command == NULL || manifest == NULL ||
        compiled_capabilities == NULL || runtime_configuration_out == NULL ||
        command->sample_interval_s < 30U ||
        !command_matches_manifest(command, manifest))
        return false;

    tecla_wire_v3_manifest_config_t candidate = *manifest;
    candidate.sample_interval_s = command->sample_interval_s;
    return tecla_node_manifest_apply_runtime(&candidate,
        compiled_capabilities, runtime_configuration_out) ==
        TECLA_NODE_MANIFEST_OK;
}

void tecla_node_command_state_clear(tecla_node_command_state_t *state)
{
    if (state != NULL) memset(state, 0, sizeof(*state));
}

tecla_node_command_decision_t tecla_node_command_decide(
    const tecla_wire_v3_command_config_t *command,
    const tecla_wire_v3_manifest_config_t *manifest,
    const tecla_wire_v3_capabilities_t *compiled_capabilities,
    const tecla_node_command_state_t *state,
    uint8_t *reason_out)
{
    if (reason_out != NULL) *reason_out = TECLA_NODE_COMMAND_REASON_INVALID_STATE;
    if (command == NULL || state == NULL || reason_out == NULL) return TECLA_NODE_COMMAND_REJECT;

    uint8_t canonical[TECLA_NODE_COMMAND_PAYLOAD_PADDED_SIZE];
    if (!command_to_padded_payload(command, 1U, canonical) ||
        !uuid_is_rfc4122(command->command_id))
        return TECLA_NODE_COMMAND_REJECT;

    if (state->last_applied_present &&
        id_equal(command->command_id, state->last_applied.command_id)) {
        if (command_equal(command, &state->last_applied)) {
            *reason_out = 0U;
            return TECLA_NODE_COMMAND_ALREADY_APPLIED;
        }
        *reason_out = TECLA_NODE_COMMAND_REASON_COMMAND_ID_CONFLICT;
        return TECLA_NODE_COMMAND_REJECT;
    }
    if (state->last_rejected_present &&
        id_equal(command->command_id, state->last_rejected.command_id)) {
        if (command_equal(command, &state->last_rejected)) {
            *reason_out = state->last_rejected_reason;
            return TECLA_NODE_COMMAND_ALREADY_REJECTED;
        }
        *reason_out = TECLA_NODE_COMMAND_REASON_COMMAND_ID_CONFLICT;
        return TECLA_NODE_COMMAND_REJECT;
    }
    if (command->command_config_revision_expected != state->applied_revision ||
        state->applied_revision == UINT32_MAX ||
        command->command_config_revision_target <= state->applied_revision) {
        *reason_out = TECLA_NODE_COMMAND_REASON_CONFIG_REVISION_MISMATCH;
        return TECLA_NODE_COMMAND_REJECT;
    }
    if (!command_matches_manifest(command, manifest)) {
        *reason_out = TECLA_NODE_COMMAND_REASON_MANIFEST_MISMATCH;
        return TECLA_NODE_COMMAND_REJECT;
    }
    tecla_wire_v3_manifest_config_t candidate = {0};
    candidate.effective_mode = command->effective_mode;
    candidate.sample_interval_s = command->sample_interval_s;
    candidate.management_poll_interval_s = command->management_poll_interval_s;
    candidate.slot_count = command->slot_count;
    memcpy(candidate.manifest_revision, command->manifest_revision, 32U);
    memcpy(candidate.assignment_revision, command->assignment_revision, 32U);
    memcpy(candidate.slots, command->slots, sizeof(candidate.slots));
    const tecla_node_manifest_status_t valid =
        tecla_node_manifest_validate(&candidate, compiled_capabilities);
    if (valid == TECLA_NODE_MANIFEST_UNSUPPORTED_CAPABILITY) {
        *reason_out = TECLA_NODE_COMMAND_REASON_UNSUPPORTED_SLOT;
        return TECLA_NODE_COMMAND_REJECT;
    }
    if (valid != TECLA_NODE_MANIFEST_OK ||
        !hash_nonzero(command->manifest_revision) ||
        !hash_nonzero(command->assignment_revision)) {
        *reason_out = TECLA_NODE_COMMAND_REASON_INVALID_STATE;
        return TECLA_NODE_COMMAND_REJECT;
    }
    if (state->pending_present) {
        if (id_equal(command->command_id, state->pending.command_id) &&
            command_equal(command, &state->pending)) {
            *reason_out = 0U;
            return TECLA_NODE_COMMAND_RESUME_PENDING;
        }
        *reason_out = TECLA_NODE_COMMAND_REASON_INVALID_STATE;
        return TECLA_NODE_COMMAND_REJECT;
    }
    *reason_out = 0U;
    return TECLA_NODE_COMMAND_NEW;
}

bool tecla_node_command_set_pending(
    tecla_node_command_state_t *state,
    const tecla_wire_v3_command_config_t *command)
{
    if (state == NULL || command == NULL || state->pending_present ||
        command->command_config_revision_expected != state->applied_revision ||
        state->applied_revision == UINT32_MAX ||
        command->command_config_revision_target <= state->applied_revision ||
        !uuid_is_rfc4122(command->command_id)) return false;
    uint8_t payload[TECLA_NODE_COMMAND_PAYLOAD_PADDED_SIZE];
    if (!command_to_padded_payload(command, 1U, payload)) return false;
    state->pending = *command;
    state->pending_present = true;
    return true;
}

bool tecla_node_command_mark_applied(
    tecla_node_command_state_t *state,
    const tecla_wire_v3_command_config_t *command)
{
    if (state == NULL || command == NULL || !state->pending_present ||
        !command_equal(command, &state->pending) ||
        command->command_config_revision_expected != state->applied_revision ||
        state->applied_revision == UINT32_MAX ||
        command->command_config_revision_target <= state->applied_revision)
        return false;
    state->applied_revision = command->command_config_revision_target;
    state->last_applied = *command;
    state->last_applied_present = true;
    state->pending_present = false;
    memset(&state->pending, 0, sizeof(state->pending));
    state->last_rejected_present = false;
    state->last_rejected_reason = 0U;
    memset(&state->last_rejected, 0, sizeof(state->last_rejected));
    return true;
}

bool tecla_node_command_mark_rejected(
    tecla_node_command_state_t *state,
    const tecla_wire_v3_command_config_t *command,
    uint8_t reason)
{
    if (state == NULL || command == NULL || reason == 0U) return false;
    uint8_t payload[TECLA_NODE_COMMAND_PAYLOAD_PADDED_SIZE];
    if (!command_to_padded_payload(command, 1U, payload)) return false;
    state->last_rejected = *command;
    state->last_rejected_present = true;
    state->last_rejected_reason = reason;
    if (state->pending_present && command_equal(command, &state->pending)) {
        state->pending_present = false;
        memset(&state->pending, 0, sizeof(state->pending));
    }
    return true;
}

static bool state_is_consistent(const tecla_node_command_state_t *state)
{
    if (state == NULL || state->last_applied_present != (state->applied_revision != 0U))
        return false;
    uint8_t payload[TECLA_NODE_COMMAND_PAYLOAD_PADDED_SIZE];
    if (state->last_applied_present &&
        (!command_to_padded_payload(&state->last_applied, 1U, payload) ||
         state->last_applied.command_config_revision_target != state->applied_revision))
        return false;
    if (state->last_rejected_present &&
        (state->last_rejected_reason == 0U ||
         !command_to_padded_payload(&state->last_rejected, 1U, payload)))
        return false;
    if (!state->last_rejected_present && state->last_rejected_reason != 0U)
        return false;
    if (state->pending_present &&
        (state->applied_revision == UINT32_MAX ||
         !command_to_padded_payload(&state->pending, 1U, payload) ||
         state->pending.command_config_revision_expected != state->applied_revision ||
         state->pending.command_config_revision_target <= state->applied_revision))
        return false;
    return true;
}

bool tecla_node_command_state_encode(
    const tecla_node_command_state_t *state,
    uint32_t firmware_node_id,
    uint8_t record[TECLA_NODE_COMMAND_STATE_RECORD_SIZE])
{
    if (record == NULL || firmware_node_id == 0U || !state_is_consistent(state))
        return false;
    memset(record, 0, TECLA_NODE_COMMAND_STATE_RECORD_SIZE);
    record[0] = RECORD_MAGIC_0;
    record[1] = RECORD_MAGIC_1;
    record[2] = RECORD_MAGIC_2;
    record[3] = RECORD_MAGIC_3;
    record[4] = RECORD_VERSION;
    write_u32_le(record + 5U, firmware_node_id);
    write_u32_le(record + 9U, state->applied_revision);
    record[LAST_APPLIED_PRESENT_OFFSET] = state->last_applied_present ? 1U : 0U;
    record[LAST_REJECTED_PRESENT_OFFSET] = state->last_rejected_present ? 1U : 0U;
    record[LAST_REJECTED_REASON_OFFSET] = state->last_rejected_reason;
    record[PENDING_PRESENT_OFFSET] = state->pending_present ? 1U : 0U;
    if (state->last_applied_present && !command_to_padded_payload(
            &state->last_applied, firmware_node_id,
            record + LAST_APPLIED_PAYLOAD_OFFSET)) return false;
    if (state->last_rejected_present && !command_to_padded_payload(
            &state->last_rejected, firmware_node_id,
            record + LAST_REJECTED_PAYLOAD_OFFSET)) return false;
    if (state->pending_present && !command_to_padded_payload(
            &state->pending, firmware_node_id,
            record + PENDING_PAYLOAD_OFFSET)) return false;
    write_u32_le(record + RECORD_CRC_OFFSET,
        crc32_ieee(record, RECORD_CRC_OFFSET));
    return true;
}

static bool all_zero(const uint8_t *bytes, size_t length)
{
    uint8_t combined = 0U;
    for (size_t i = 0U; i < length; ++i) combined |= bytes[i];
    return combined == 0U;
}

bool tecla_node_command_state_decode(
    const uint8_t *record, size_t record_length,
    uint32_t firmware_node_id,
    tecla_node_command_state_t *state_out)
{
    if (record == NULL || state_out == NULL || firmware_node_id == 0U ||
        record_length != TECLA_NODE_COMMAND_STATE_RECORD_SIZE ||
        record[0] != RECORD_MAGIC_0 || record[1] != RECORD_MAGIC_1 ||
        record[2] != RECORD_MAGIC_2 || record[3] != RECORD_MAGIC_3 ||
        record[4] != RECORD_VERSION || read_u32_le(record + 5U) != firmware_node_id ||
        record[LAST_APPLIED_PRESENT_OFFSET] > 1U ||
        record[LAST_REJECTED_PRESENT_OFFSET] > 1U ||
        record[PENDING_PRESENT_OFFSET] > 1U ||
        read_u32_le(record + RECORD_CRC_OFFSET) != crc32_ieee(record, RECORD_CRC_OFFSET))
        return false;

    tecla_node_command_state_t decoded = {0};
    decoded.applied_revision = read_u32_le(record + 9U);
    decoded.last_applied_present = record[LAST_APPLIED_PRESENT_OFFSET] != 0U;
    decoded.last_rejected_present = record[LAST_REJECTED_PRESENT_OFFSET] != 0U;
    decoded.last_rejected_reason = record[LAST_REJECTED_REASON_OFFSET];
    decoded.pending_present = record[PENDING_PRESENT_OFFSET] != 0U;
    if (decoded.last_applied_present) {
        if (!padded_payload_to_command(record + LAST_APPLIED_PAYLOAD_OFFSET,
                firmware_node_id, &decoded.last_applied)) return false;
    } else if (!all_zero(record + LAST_APPLIED_PAYLOAD_OFFSET,
            TECLA_NODE_COMMAND_PAYLOAD_PADDED_SIZE)) return false;
    if (decoded.last_rejected_present) {
        if (!padded_payload_to_command(record + LAST_REJECTED_PAYLOAD_OFFSET,
                firmware_node_id, &decoded.last_rejected)) return false;
    } else if (!all_zero(record + LAST_REJECTED_PAYLOAD_OFFSET,
            TECLA_NODE_COMMAND_PAYLOAD_PADDED_SIZE)) return false;
    if (decoded.pending_present) {
        if (!padded_payload_to_command(record + PENDING_PAYLOAD_OFFSET,
                firmware_node_id, &decoded.pending)) return false;
    } else if (!all_zero(record + PENDING_PAYLOAD_OFFSET,
            TECLA_NODE_COMMAND_PAYLOAD_PADDED_SIZE)) return false;
    if (!state_is_consistent(&decoded)) return false;
    *state_out = decoded;
    return true;
}
