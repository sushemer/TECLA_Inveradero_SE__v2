#include "../src/configuracion/command_config_state.h"

#include <assert.h>
#include <string.h>

static tecla_wire_v3_command_config_t command(uint32_t expected,
                                               uint32_t target,
                                               uint8_t id_tail)
{
    tecla_wire_v3_command_config_t result = {0};
    result.command_id[0] = 0x41U;
    result.command_id[6] = 0x40U;
    result.command_id[8] = 0x80U;
    result.command_id[15] = id_tail;
    result.command_config_revision_expected = expected;
    result.command_config_revision_target = target;
    result.effective_mode = 1U;
    result.sample_interval_s = 1200U;
    result.management_poll_interval_s = 600U;
    result.slot_count = 1U;
    memset(result.manifest_revision, 0xA1, sizeof(result.manifest_revision));
    memset(result.assignment_revision, 0xB2, sizeof(result.assignment_revision));
    result.slots[0] = (tecla_wire_v3_slot_t){
        .slot_code = 1U, .estado_administrativo = 1U, .enabled = 1U
    };
    return result;
}

static tecla_wire_v3_manifest_config_t manifest(void)
{
    tecla_wire_v3_manifest_config_t result = {0};
    result.effective_mode = 1U;
    result.sample_interval_s = 1200U;
    result.management_poll_interval_s = 600U;
    result.slot_count = 1U;
    memset(result.manifest_revision, 0xA1, sizeof(result.manifest_revision));
    memset(result.assignment_revision, 0xB2, sizeof(result.assignment_revision));
    result.slots[0] = (tecla_wire_v3_slot_t){
        .slot_code = 1U, .estado_administrativo = 1U, .enabled = 1U
    };
    return result;
}

static tecla_wire_v3_capabilities_t capabilities(void)
{
    tecla_wire_v3_capabilities_t result = {0};
    result.slot_count = 1U;
    result.slots[0].slot_code = 1U;
    result.slots[0].measurement_count = 2U;
    result.slots[0].measurement_codes[0] = 1U;
    result.slots[0].measurement_codes[1] = 2U;
    return result;
}

static void test_new_pending_applied_and_duplicate(void)
{
    const uint32_t node_id = 17U;
    tecla_node_command_state_t state;
    tecla_node_command_state_clear(&state);
    const tecla_wire_v3_manifest_config_t current_manifest = manifest();
    const tecla_wire_v3_capabilities_t compiled = capabilities();
    /* API starts desired revision at 1, so the first emitted command may
     * legitimately target revision 2 while the node has applied revision 0. */
    tecla_wire_v3_command_config_t first = command(0U, 2U, 1U);
    first.sample_interval_s = 1800U;
    tecla_configuracion_nodo_t runtime = {0};
    assert(tecla_node_command_apply_runtime(&first, &current_manifest,
        &compiled, &runtime));
    assert(runtime.intervalo_lectura_s == 1800U);
    uint8_t reason = 255U;
    assert(tecla_node_command_decide(&first, &current_manifest, &compiled,
        &state, &reason) == TECLA_NODE_COMMAND_NEW && reason == 0U);
    assert(!tecla_node_command_mark_applied(&state, &first));
    assert(tecla_node_command_set_pending(&state, &first));
    assert(tecla_node_command_decide(&first, &current_manifest, &compiled,
        &state, &reason) == TECLA_NODE_COMMAND_RESUME_PENDING);

    uint8_t record[TECLA_NODE_COMMAND_STATE_RECORD_SIZE];
    assert(tecla_node_command_state_encode(&state, node_id, record));
    tecla_node_command_state_t restored;
    assert(tecla_node_command_state_decode(record, sizeof(record), node_id,
        &restored));
    assert(restored.pending_present && restored.applied_revision == 0U);
    assert(tecla_node_command_mark_applied(&restored, &first));
    assert(restored.applied_revision == 2U && !restored.pending_present);
    assert(tecla_node_command_decide(&first, &current_manifest, &compiled,
        &restored, &reason) == TECLA_NODE_COMMAND_ALREADY_APPLIED);
    assert(tecla_node_command_state_encode(&restored, node_id, record));
    assert(tecla_node_command_state_decode(record, sizeof(record), node_id,
        &state));
    assert(state.last_applied_present && state.applied_revision == 2U);

    /* Subsequent commands advance monotonically, but do not need to be
     * adjacent if the API revision baseline contains an unapplied value. */
    tecla_wire_v3_command_config_t second = command(2U, 4U, 8U);
    assert(tecla_node_command_decide(&second, &current_manifest, &compiled,
        &state, &reason) == TECLA_NODE_COMMAND_NEW);
    assert(tecla_node_command_set_pending(&state, &second));
    assert(tecla_node_command_mark_applied(&state, &second));
    assert(state.applied_revision == 4U);
}

static void test_revision_manifest_and_identity_conflicts(void)
{
    tecla_node_command_state_t state;
    tecla_node_command_state_clear(&state);
    const tecla_wire_v3_manifest_config_t current_manifest = manifest();
    const tecla_wire_v3_capabilities_t compiled = capabilities();
    tecla_wire_v3_command_config_t incoming = command(1U, 2U, 2U);
    uint8_t reason = 0U;
    assert(tecla_node_command_decide(&incoming, &current_manifest, &compiled,
        &state, &reason) == TECLA_NODE_COMMAND_REJECT);
    assert(reason == TECLA_NODE_COMMAND_REASON_CONFIG_REVISION_MISMATCH);

    /* The wire requires target>expected; a well-formed command still cannot
     * roll the applied revision backwards. */
    state.applied_revision = 2U;
    incoming = command(0U, 1U, 9U);
    assert(tecla_node_command_decide(&incoming, &current_manifest, &compiled,
        &state, &reason) == TECLA_NODE_COMMAND_REJECT);
    assert(reason == TECLA_NODE_COMMAND_REASON_CONFIG_REVISION_MISMATCH);
    tecla_node_command_state_clear(&state);

    incoming = command(0U, 1U, 3U);
    incoming.assignment_revision[0] ^= 0x01U;
    assert(tecla_node_command_decide(&incoming, &current_manifest, &compiled,
        &state, &reason) == TECLA_NODE_COMMAND_REJECT);
    assert(reason == TECLA_NODE_COMMAND_REASON_MANIFEST_MISMATCH);

    incoming = command(0U, 1U, 7U);
    assert(tecla_node_command_set_pending(&state, &incoming));
    tecla_wire_v3_manifest_config_t changed_manifest = current_manifest;
    changed_manifest.manifest_revision[1] ^= 0x01U;
    assert(tecla_node_command_decide(&incoming, &changed_manifest, &compiled,
        &state, &reason) == TECLA_NODE_COMMAND_REJECT);
    assert(reason == TECLA_NODE_COMMAND_REASON_MANIFEST_MISMATCH);
    assert(tecla_node_command_mark_rejected(&state, &incoming, reason));

    incoming = command(0U, 1U, 4U);
    /* The prior rejected result is retained, but does not advance revision. */
    incoming.slots[0].slot_code = 2U;
    assert(tecla_node_command_decide(&incoming, &current_manifest, &compiled,
        &state, &reason) == TECLA_NODE_COMMAND_REJECT);
    assert(reason == TECLA_NODE_COMMAND_REASON_MANIFEST_MISMATCH);

    incoming = command(0U, 1U, 5U);
    assert(tecla_node_command_set_pending(&state, &incoming));
    tecla_wire_v3_command_config_t conflicting = incoming;
    conflicting.sample_interval_s = 2400U;
    assert(tecla_node_command_decide(&conflicting, &current_manifest, &compiled,
        &state, &reason) == TECLA_NODE_COMMAND_REJECT);
    assert(reason == TECLA_NODE_COMMAND_REASON_INVALID_STATE);
    assert(tecla_node_command_mark_applied(&state, &incoming));
    conflicting = incoming;
    conflicting.sample_interval_s = 2400U;
    assert(tecla_node_command_decide(&conflicting, &current_manifest, &compiled,
        &state, &reason) == TECLA_NODE_COMMAND_REJECT);
    assert(reason == TECLA_NODE_COMMAND_REASON_COMMAND_ID_CONFLICT);
}

static void test_rejected_dedup_and_record_integrity(void)
{
    tecla_node_command_state_t state;
    tecla_node_command_state_clear(&state);
    const tecla_wire_v3_manifest_config_t current_manifest = manifest();
    const tecla_wire_v3_capabilities_t compiled = capabilities();
    tecla_wire_v3_command_config_t incoming = command(0U, 1U, 6U);
    incoming.assignment_revision[0] ^= 0x01U;
    uint8_t reason = 0U;
    assert(tecla_node_command_decide(&incoming, &current_manifest, &compiled,
        &state, &reason) == TECLA_NODE_COMMAND_REJECT);
    assert(reason == TECLA_NODE_COMMAND_REASON_MANIFEST_MISMATCH);
    assert(tecla_node_command_mark_rejected(&state, &incoming, reason));
    assert(tecla_node_command_decide(&incoming, &current_manifest, &compiled,
        &state, &reason) == TECLA_NODE_COMMAND_ALREADY_REJECTED);
    assert(reason == TECLA_NODE_COMMAND_REASON_MANIFEST_MISMATCH);

    uint8_t record[TECLA_NODE_COMMAND_STATE_RECORD_SIZE];
    assert(tecla_node_command_state_encode(&state, 17U, record));
    tecla_node_command_state_t restored;
    assert(tecla_node_command_state_decode(record, sizeof(record), 17U,
        &restored));
    assert(restored.last_rejected_present && restored.last_rejected_reason ==
        TECLA_NODE_COMMAND_REASON_MANIFEST_MISMATCH);
    assert(!tecla_node_command_state_decode(record, sizeof(record), 18U,
        &restored));
    record[70] ^= 0x80U;
    assert(!tecla_node_command_state_decode(record, sizeof(record), 17U,
        &restored));
}

int main(void)
{
    test_new_pending_applied_and_duplicate();
    test_revision_manifest_and_identity_conflicts();
    test_rejected_dedup_and_record_integrity();
    return 0;
}
