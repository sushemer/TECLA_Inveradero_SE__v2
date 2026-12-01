#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "command_queue.h"

static tecla_gateway_command_t make_command(uint8_t id, uint32_t node_id)
{
    tecla_gateway_command_t command = {0};
    command.command_id[0] = id;
    command.firmware_node_id = node_id;
    command.config_revision_expected = 1U;
    command.config_revision_target = 2U;
    command.expires_at_epoch_s = 1000U;
    command.payload_length = 1U;
    command.command_type = 1U;
    command.payload[0] = id;
    return command;
}

static void authorize(tecla_gateway_command_t *command,
                      uint32_t queue_sequence,
                      uint8_t lease_seed)
{
    tecla_gateway_dispatch_authorization_t authorization = {0};
    memcpy(authorization.command_id, command->command_id,
           sizeof(authorization.command_id));
    authorization.delivery_lease_id[0] = lease_seed;
    authorization.firmware_node_id = command->firmware_node_id;
    authorization.config_revision_expected = command->config_revision_expected;
    authorization.config_revision_target = command->config_revision_target;
    authorization.delivery_attempts = 1U;
    authorization.radio_send_budget = 1U;
    authorization.delivery_authorized = true;
    authorization.deadline_monotonic_ms = 20000U;
    assert(tecla_gateway_command_queue_mark_dispatch_authorized(
        queue_sequence, &authorization, 1000U) == ESP_OK);
}

static tecla_gateway_server_terminal_result_t server_result(
    const tecla_gateway_command_t *command,
    tecla_gateway_command_state_t state,
    uint8_t boot_seed,
    uint32_t sequence)
{
    tecla_gateway_server_terminal_result_t result = {0};
    memcpy(result.command_id, command->command_id, sizeof(result.command_id));
    result.node_boot_id[0] = boot_seed;
    result.firmware_node_id = command->firmware_node_id;
    result.config_revision_expected = command->config_revision_expected;
    result.config_revision_target = command->config_revision_target;
    result.config_revision_applied = state == TECLA_GATEWAY_CMD_APPLIED
        ? command->config_revision_target : 0U;
    result.node_sequence = sequence;
    result.state = state;
    return result;
}

static void expect_removed(uint32_t queue_sequence)
{
    tecla_gateway_command_t command = {0};
    assert(tecla_gateway_command_queue_remove_reported(queue_sequence) == ESP_OK);
    assert(tecla_gateway_command_queue_peek(&command) == ESP_ERR_NOT_FOUND);
}

int main(void)
{
    (void)remove("queue.nvs");

    uint8_t pending = 0U;
    uint8_t recovered = 0U;
    assert(tecla_gateway_command_queue_init(&pending, &recovered) == ESP_OK);
    assert(pending == 0U && recovered == 0U);

    /* A server result can recover a durable in-flight command after reboot. */
    tecla_gateway_command_t command = make_command(1U, 101U);
    uint32_t sequence = 0U;
    assert(tecla_gateway_command_queue_enqueue(&command, &sequence) == ESP_OK);
    authorize(&command, sequence, 0x81U);
    tecla_gateway_command_t stored = {0};
    assert(tecla_gateway_command_queue_peek(&stored) == ESP_OK);
    tecla_gateway_command_ack_t received = {0};
    memcpy(received.command_id, command.command_id, sizeof(received.command_id));
    received.firmware_node_id = command.firmware_node_id;
    received.config_revision_expected = command.config_revision_expected;
    received.node_boot_id[0] = 0xA1U;
    received.node_sequence = 5U;
    received.state = TECLA_GATEWAY_CMD_RECEIVED_NODE;
    assert(tecla_gateway_command_queue_mark_result(sequence, &received) == ESP_OK);

    tecla_gateway_server_terminal_result_t final = server_result(
        &command, TECLA_GATEWAY_CMD_APPLIED, 0xA1U, 6U);
    tecla_gateway_server_terminal_result_t mismatch = final;
    mismatch.config_revision_target++;
    const esp_err_t revision_mismatch_err =
        tecla_gateway_command_queue_reconcile_server_result(sequence, &mismatch);
    assert(revision_mismatch_err == ESP_ERR_INVALID_ARG ||
           revision_mismatch_err == ESP_ERR_INVALID_STATE);
    mismatch = final;
    mismatch.node_sequence = 5U;
    assert(tecla_gateway_command_queue_reconcile_server_result(
        sequence, &mismatch) == ESP_ERR_INVALID_STATE);
    assert(tecla_gateway_command_queue_reconcile_server_result(sequence, &final) == ESP_OK);
    assert(tecla_gateway_command_queue_reconcile_server_result(sequence, &final) == ESP_OK);
    assert(tecla_gateway_command_queue_peek(&stored) == ESP_OK);
    assert(stored.state == TECLA_GATEWAY_CMD_APPLIED);
    assert(stored.config_revision_applied == command.config_revision_target);
    expect_removed(sequence);

    /* A rejection from the authenticated server also resolves a command. */
    command = make_command(2U, 102U);
    assert(tecla_gateway_command_queue_enqueue(&command, &sequence) == ESP_OK);
    authorize(&command, sequence, 0x82U);
    final = server_result(&command, TECLA_GATEWAY_CMD_REJECTED, 0xA2U, 1U);
    assert(tecla_gateway_command_queue_reconcile_server_result(sequence, &final) == ESP_OK);
    assert(tecla_gateway_command_queue_peek(&stored) == ESP_OK);
    assert(stored.state == TECLA_GATEWAY_CMD_REJECTED);
    expect_removed(sequence);

    /* A late terminal result reconciles a confirmed UNKNOWN tombstone. */
    command = make_command(3U, 103U);
    assert(tecla_gateway_command_queue_enqueue(&command, &sequence) == ESP_OK);
    authorize(&command, sequence, 0x83U);
    tecla_gateway_server_unknown_t unknown = {0};
    memcpy(unknown.command_id, command.command_id, sizeof(unknown.command_id));
    unknown.firmware_node_id = command.firmware_node_id;
    unknown.config_revision_expected = command.config_revision_expected;
    unknown.config_revision_target = command.config_revision_target;
    unknown.expired_at_epoch_s = command.expires_at_epoch_s;
    unknown.server_reports_unknown = true;
    assert(tecla_gateway_command_queue_mark_server_unknown(sequence, &unknown) == ESP_OK);
    tecla_gateway_unknown_server_ack_t unknown_ack = {0};
    memcpy(unknown_ack.command_id, command.command_id, sizeof(unknown_ack.command_id));
    unknown_ack.firmware_node_id = command.firmware_node_id;
    unknown_ack.config_revision_expected = command.config_revision_expected;
    unknown_ack.config_revision_target = command.config_revision_target;
    unknown_ack.result_status = TECLA_GATEWAY_RESULT_STATUS_UNKNOWN;
    unknown_ack.ack_stage = TECLA_GATEWAY_ACK_STAGE_UNKNOWN_CONFIRMED;
    unknown_ack.gateway_queue_terminal = true;
    unknown_ack.remove_reported = true;
    unknown_ack.expired_at_epoch_s = unknown.expired_at_epoch_s;
    assert(tecla_gateway_command_queue_release_unknown(sequence, &unknown_ack) == ESP_OK);
    final = server_result(&command, TECLA_GATEWAY_CMD_APPLIED, 0xA3U, 8U);
    assert(tecla_gateway_command_queue_reconcile_server_result(sequence, &final) == ESP_OK);
    assert(tecla_gateway_command_queue_get_deadletter_count(&pending) == ESP_OK);
    assert(pending == 1U);
    expect_removed(sequence);
    assert(tecla_gateway_command_queue_get_deadletter_count(&pending) == ESP_OK);
    assert(pending == 0U);

    /* A terminal node ACK can arrive even if its preceding RECEIVED_NODE ACK
     * was lost. It is accepted only after a server-authorized dispatch. */
    command = make_command(4U, 104U);
    assert(tecla_gateway_command_queue_enqueue(&command, &sequence) == ESP_OK);
    tecla_gateway_command_ack_t direct_ack = {0};
    memcpy(direct_ack.command_id, command.command_id,
           sizeof(direct_ack.command_id));
    direct_ack.firmware_node_id = command.firmware_node_id;
    direct_ack.config_revision_expected = command.config_revision_expected;
    direct_ack.node_boot_id[0] = 0xB4U;
    direct_ack.node_sequence = 7U;
    direct_ack.config_revision_applied = command.config_revision_target;
    direct_ack.state = TECLA_GATEWAY_CMD_APPLIED;
    assert(tecla_gateway_command_queue_mark_result(sequence, &direct_ack) ==
           ESP_ERR_INVALID_STATE);
    authorize(&command, sequence, 0x84U);
    assert(tecla_gateway_command_queue_mark_result(sequence, &direct_ack) == ESP_OK);
    assert(tecla_gateway_command_queue_peek(&stored) == ESP_OK);
    assert(stored.state == TECLA_GATEWAY_CMD_APPLIED);
    expect_removed(sequence);

    command = make_command(5U, 105U);
    assert(tecla_gateway_command_queue_enqueue(&command, &sequence) == ESP_OK);
    authorize(&command, sequence, 0x85U);
    memset(&direct_ack, 0, sizeof(direct_ack));
    memcpy(direct_ack.command_id, command.command_id,
           sizeof(direct_ack.command_id));
    direct_ack.firmware_node_id = command.firmware_node_id;
    direct_ack.config_revision_expected = command.config_revision_expected;
    direct_ack.node_boot_id[0] = 0xB5U;
    direct_ack.node_sequence = 8U;
    direct_ack.state = TECLA_GATEWAY_CMD_REJECTED;
    direct_ack.result_code = 3U;
    assert(tecla_gateway_command_queue_mark_result(sequence, &direct_ack) == ESP_OK);
    assert(tecla_gateway_command_queue_peek(&stored) == ESP_OK);
    assert(stored.state == TECLA_GATEWAY_CMD_REJECTED);
    expect_removed(sequence);

    puts("PASS: server reconciliation, direct terminal radio ACK, identity/revision guards, and UNKNOWN tombstone recovery");
    (void)remove("queue.nvs");
    return 0;
}
