#include "command_wire_bridge.h"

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

int main(void)
{
    test_received_node_maps_and_correlates();
    test_applied_requires_target_revision();
    test_rejected_preserves_reason();
    test_wrong_envelope_is_rejected();
    test_invalid_stage_session_and_sequence_rejected();
    puts("PASS command_wire_ack_mapping_correlation_and_rejection");
    return 0;
}
