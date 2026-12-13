#include "puente_ordenes_radio.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static void set_identity(tecla_gateway_command_t *command,
                         tecla_wire_v3_header_t *header,
                         tecla_wire_v3_command_ack_t *wire_ack)
{
    memset(command, 0, sizeof(*command));
    memset(header, 0, sizeof(*header));
    memset(wire_ack, 0, sizeof(*wire_ack));
    memset(command->command_id, 0xA1, sizeof(command->command_id));
    memcpy(wire_ack->command_id, command->command_id,
           sizeof(wire_ack->command_id));
    memset(header->boot_id, 0xB2, sizeof(header->boot_id));
    command->firmware_node_id = 70001U;
    command->config_revision_expected = 4U;
    command->config_revision_target = 5U;
    header->firmware_node_id = command->firmware_node_id;
    header->seq = 9U;
    header->type = TECLA_WIRE_V3_COMMAND_ACK;
    wire_ack->command_config_revision_expected = 4U;
    wire_ack->command_config_revision_target = 5U;
}

static void test_received_node_maps_and_correlates(void)
{
    tecla_gateway_command_t command;
    tecla_wire_v3_header_t header;
    tecla_wire_v3_command_ack_t wire_ack;
    tecla_gateway_command_ack_t result;
    set_identity(&command, &header, &wire_ack);
    wire_ack.stage = 1U;
    wire_ack.reason = 0U;
    assert(tecla_gateway_command_wire_ack_to_queue(
        &command, &header, &wire_ack, &result));
    assert(result.state == TECLA_GATEWAY_CMD_RECEIVED_NODE);
    assert(result.firmware_node_id == 70001U);
    assert(result.config_revision_expected == 4U);
    assert(result.config_revision_applied == 0U);
    assert(result.node_sequence == 9U);
    assert(memcmp(result.command_id, command.command_id, 16U) == 0);
    assert(memcmp(result.node_boot_id, header.boot_id, 16U) == 0);
}

static void test_applied_requires_target_revision(void)
{
    tecla_gateway_command_t command;
    tecla_wire_v3_header_t header;
    tecla_wire_v3_command_ack_t wire_ack;
    tecla_gateway_command_ack_t result;
    set_identity(&command, &header, &wire_ack);
    wire_ack.stage = 2U;
    wire_ack.command_config_revision_applied = 5U;
    assert(tecla_gateway_command_wire_ack_to_queue(
        &command, &header, &wire_ack, &result));
    assert(result.state == TECLA_GATEWAY_CMD_APPLIED);
    wire_ack.command_config_revision_applied = 4U;
    assert(!tecla_gateway_command_wire_ack_to_queue(
        &command, &header, &wire_ack, &result));
}

static void test_rejected_preserves_reason(void)
{
    tecla_gateway_command_t command;
    tecla_wire_v3_header_t header;
    tecla_wire_v3_command_ack_t wire_ack;
    tecla_gateway_command_ack_t result;
    set_identity(&command, &header, &wire_ack);
    wire_ack.stage = 3U;
    wire_ack.reason = 7U;
    assert(tecla_gateway_command_wire_ack_to_queue(
        &command, &header, &wire_ack, &result));
    assert(result.state == TECLA_GATEWAY_CMD_REJECTED);
    assert(result.result_code == 7U);
}

static void test_wrong_envelope_is_rejected(void)
{
    tecla_gateway_command_t command;
    tecla_wire_v3_header_t header;
    tecla_wire_v3_command_ack_t wire_ack;
    tecla_gateway_command_ack_t result;
    set_identity(&command, &header, &wire_ack);
    wire_ack.stage = 2U;
    wire_ack.command_config_revision_applied = 5U;
    wire_ack.command_id[0] ^= 1U;
    assert(!tecla_gateway_command_wire_ack_to_queue(
        &command, &header, &wire_ack, &result));
    wire_ack.command_id[0] ^= 1U;
    header.firmware_node_id++;
    assert(!tecla_gateway_command_wire_ack_to_queue(
        &command, &header, &wire_ack, &result));
    header.firmware_node_id--;
    wire_ack.command_config_revision_expected++;
    assert(!tecla_gateway_command_wire_ack_to_queue(
        &command, &header, &wire_ack, &result));
    wire_ack.command_config_revision_expected--;
    header.type = TECLA_WIRE_V3_TELEMETRY_ACK;
    assert(!tecla_gateway_command_wire_ack_to_queue(
        &command, &header, &wire_ack, &result));
}

static void test_invalid_stage_session_and_sequence_rejected(void)
{
    tecla_gateway_command_t command;
    tecla_wire_v3_header_t header;
    tecla_wire_v3_command_ack_t wire_ack;
    tecla_gateway_command_ack_t result;
    set_identity(&command, &header, &wire_ack);
    wire_ack.stage = 9U;
    assert(!tecla_gateway_command_wire_ack_to_queue(
        &command, &header, &wire_ack, &result));
    wire_ack.stage = 1U;
    header.seq = UINT32_MAX;
    assert(!tecla_gateway_command_wire_ack_to_queue(
        &command, &header, &wire_ack, &result));
    header.seq = 9U;
    memset(header.boot_id, 0, sizeof(header.boot_id));
    assert(!tecla_gateway_command_wire_ack_to_queue(
        &command, &header, &wire_ack, &result));
}

static tecla_wire_v3_command_config_t sample_wire_config(void)
{
    tecla_wire_v3_command_config_t config = {0};
    config.command_id[0] = 0xA1U;
    config.command_id[6] = 0x40U;
    config.command_id[8] = 0x80U;
    config.command_config_revision_expected = 0U;
    config.command_config_revision_target = 2U;
    config.effective_mode = 1U;
    config.sample_interval_s = 600U;
    config.management_poll_interval_s = 600U;
    config.slot_count = 2U;
    memset(config.manifest_revision, 0x11, sizeof(config.manifest_revision));
    memset(config.assignment_revision, 0x22, sizeof(config.assignment_revision));
    config.slots[0] = (tecla_wire_v3_slot_t){
        .slot_code = 1U, .estado_administrativo = 1U, .enabled = 1U
    };
    config.slots[1] = (tecla_wire_v3_slot_t){
        .slot_code = 2U, .estado_administrativo = 1U, .enabled = 1U
    };
    return config;
}

static void test_config_payload_persistence_and_session_frame(void)
{
    tecla_gateway_command_t queued = {0};
    tecla_wire_v3_command_config_t config = sample_wire_config();
    memcpy(queued.command_id, config.command_id, sizeof(queued.command_id));
    queued.firmware_node_id = 70001U;
    queued.config_revision_expected = config.command_config_revision_expected;
    queued.config_revision_target = config.command_config_revision_target;
    queued.expires_at_epoch_s = 1790000000U;
    assert(tecla_gateway_command_wire_config_to_queue(&config, &queued));
    assert(queued.command_type == TECLA_WIRE_V3_COMMAND_CONFIG);
    assert(queued.payload_length == 102U);

    const uint8_t boot_id[16] = {
        0x4DU, 0x8BU, 0x49U, 0xE4U, 0x3FU, 0xC4U, 0x43U, 0xC9U,
        0x92U, 0xA5U, 0x8AU, 0xC6U, 0x82U, 0x19U, 0xEAU, 0xAFU
    };
    uint8_t frame[TECLA_WIRE_V3_MAX_FRAME_SIZE];
    size_t frame_length = 0U;
    assert(tecla_gateway_command_wire_config_frame(&queued, boot_id, 17U,
        frame, sizeof(frame), &frame_length));
    tecla_wire_v3_header_t header;
    tecla_wire_v3_message_t decoded;
    assert(tecla_wire_v3_decode_typed(frame, frame_length, &header, &decoded) ==
        TECLA_WIRE_V3_OK);
    assert(header.firmware_node_id == queued.firmware_node_id);
    assert(header.seq == 17U && memcmp(header.boot_id, boot_id, 16U) == 0);
    assert(decoded.command_config.command_config_revision_target == 2U);
    assert(decoded.command_config.slot_count == 2U);
    assert(decoded.command_config.slots[1].slot_code == 2U);

    uint8_t small_frame[TECLA_WIRE_V3_HEADER_SIZE];
    assert(!tecla_gateway_command_wire_config_frame(&queued, boot_id, 17U,
        small_frame, sizeof(small_frame), &frame_length));
    assert(!tecla_gateway_command_wire_config_frame(&queued, boot_id, 0U,
        frame, sizeof(frame), &frame_length));

    queued.payload[20U] ^= 1U;
    assert(!tecla_gateway_command_wire_config_frame(&queued, boot_id, 18U,
        frame, sizeof(frame), &frame_length));
}

static void test_config_queue_identity_and_revision_are_bound(void)
{
    tecla_gateway_command_t queued = {0};
    tecla_wire_v3_command_config_t config = sample_wire_config();
    memset(queued.command_id, 0xBB, sizeof(queued.command_id));
    queued.firmware_node_id = 70001U;
    queued.config_revision_target = 2U;
    assert(!tecla_gateway_command_wire_config_to_queue(&config, &queued));

    memcpy(queued.command_id, config.command_id, sizeof(queued.command_id));
    queued.config_revision_expected = 1U;
    assert(!tecla_gateway_command_wire_config_to_queue(&config, &queued));
    queued.config_revision_expected = 1U;
    queued.config_revision_target = 1U;
    config.command_config_revision_expected = 1U;
    config.command_config_revision_target = 1U;
    assert(!tecla_gateway_command_wire_config_to_queue(&config, &queued));
}

int main(void)
{
    test_received_node_maps_and_correlates();
    test_applied_requires_target_revision();
    test_rejected_preserves_reason();
    test_wrong_envelope_is_rejected();
    test_invalid_stage_session_and_sequence_rejected();
    test_config_payload_persistence_and_session_frame();
    test_config_queue_identity_and_revision_are_bound();
    puts("PASS command_wire_ack_and_config_payload_bridge");
    return 0;
}
