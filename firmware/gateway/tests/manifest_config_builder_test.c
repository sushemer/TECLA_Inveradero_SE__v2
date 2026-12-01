#include "../src/telemetry/manifest_config_builder.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static tecla_gateway_manifest_node_view_t node_fixture(void)
{
    tecla_gateway_manifest_node_view_t node = {0};
    node.sample_interval_seconds = 600U;
    node.management_poll_interval_seconds = 600U;
    node.administrative_state = TECLA_GATEWAY_ADMIN_OPERATIONAL;
    node.slot_count = 3U;
    node.slots[0] = (tecla_gateway_manifest_slot_view_t){1U,
        TECLA_GATEWAY_ADMIN_OPERATIONAL};
    node.slots[1] = (tecla_gateway_manifest_slot_view_t){2U,
        TECLA_GATEWAY_ADMIN_MAINTENANCE};
    node.slots[2] = (tecla_gateway_manifest_slot_view_t){0U,
        TECLA_GATEWAY_ADMIN_OPERATIONAL};
    return node;
}

int main(void)
{
    tecla_gateway_manifest_node_view_t node = node_fixture();
    uint8_t manifest[32];
    uint8_t assignment[32];
    memset(manifest, 0x31, sizeof(manifest));
    memset(assignment, 0x52, sizeof(assignment));
    tecla_wire_v3_manifest_config_t config = {0};
    assert(tecla_gateway_manifest_config_build(&node, manifest, assignment,
        &config) == TECLA_GATEWAY_MANIFEST_CONFIG_OK);
    assert(config.effective_mode == 1U && config.sample_interval_s == 600U &&
           config.management_poll_interval_s == 600U && config.slot_count == 2U);
    assert(config.slots[0].slot_code == 1U && config.slots[0].enabled == 1U);
    assert(config.slots[1].slot_code == 2U && config.slots[1].enabled == 1U &&
           config.slots[1].estado_administrativo == 3U);
    assert(tecla_gateway_manifest_config_has_enabled_slots(&config));

    node.administrative_state = TECLA_GATEWAY_ADMIN_INACTIVE;
    assert(tecla_gateway_manifest_config_build(&node, manifest, assignment,
        &config) == TECLA_GATEWAY_MANIFEST_CONFIG_OK);
    assert(config.effective_mode == 2U && config.slots[0].enabled == 0U);
    node.administrative_state = TECLA_GATEWAY_ADMIN_MAINTENANCE;
    assert(tecla_gateway_manifest_config_build(&node, manifest, assignment,
        &config) == TECLA_GATEWAY_MANIFEST_CONFIG_OK);
    assert(config.effective_mode == 3U && config.slots[0].enabled == 0U);
    assert(!tecla_gateway_manifest_config_has_enabled_slots(&config));

    node = node_fixture();
    node.slot_count = 0U;
    assert(tecla_gateway_manifest_config_build(&node, manifest, assignment,
        &config) == TECLA_GATEWAY_MANIFEST_CONFIG_OK);
    assert(config.slot_count == 0U &&
           !tecla_gateway_manifest_config_has_enabled_slots(&config));
    node = node_fixture();
    node.sample_interval_seconds = 1800U;
    assert(tecla_gateway_manifest_config_build(&node, manifest, assignment,
        &config) == TECLA_GATEWAY_MANIFEST_CONFIG_INVALID_INTERVAL);
    node = node_fixture();
    node.slots[1].slot_code = 1U;
    assert(tecla_gateway_manifest_config_build(&node, manifest, assignment,
        &config) == TECLA_GATEWAY_MANIFEST_CONFIG_DUPLICATE_SLOT);
    memset(assignment, 0, sizeof(assignment));
    assert(tecla_gateway_manifest_config_build(&node, manifest, assignment,
        &config) == TECLA_GATEWAY_MANIFEST_CONFIG_INVALID_HASH);
    puts("PASS gateway_manifest_config_builder_modes_slots_and_bounds");
    return 0;
}
