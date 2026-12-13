#include "../../../firmware/gateway/src/telemetria/constructor_configuracion_manifiesto.h"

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
    node.administrative_state = TECLA_GATEWAY_ADMIN_FAULT;
    assert(tecla_gateway_manifest_config_build(&node, manifest, assignment,
        &config) == TECLA_GATEWAY_MANIFEST_CONFIG_OK);
    assert(config.effective_mode == 1U && config.slots[0].enabled == 1U);
    node.administrative_state = TECLA_GATEWAY_ADMIN_MAINTENANCE;
    assert(tecla_gateway_manifest_config_build(&node, manifest, assignment,
        &config) == TECLA_GATEWAY_MANIFEST_CONFIG_OK);
    assert(config.effective_mode == 3U && config.slots[0].enabled == 1U &&
           config.slots[1].enabled == 1U);
    assert(tecla_gateway_manifest_config_has_enabled_slots(&config));
    node.slots[0].administrative_state = TECLA_GATEWAY_ADMIN_INACTIVE;
    assert(tecla_gateway_manifest_config_build(&node, manifest, assignment,
        &config) == TECLA_GATEWAY_MANIFEST_CONFIG_OK);
    assert(config.slots[0].enabled == 0U && config.slots[1].enabled == 1U);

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
#if defined(CONFIG_TECLA_GATEWAY_TEST_FAST_CADENCE_30S) && CONFIG_TECLA_GATEWAY_TEST_FAST_CADENCE_30S
    node = node_fixture();
    node.sample_interval_seconds = 30U;
    assert(tecla_gateway_manifest_config_build(&node, manifest, assignment,
        &config) == TECLA_GATEWAY_MANIFEST_CONFIG_OK);
    assert(config.sample_interval_s == 30U);
#else
    node = node_fixture();
    node.sample_interval_seconds = 30U;
    assert(tecla_gateway_manifest_config_build(&node, manifest, assignment,
        &config) == TECLA_GATEWAY_MANIFEST_CONFIG_INVALID_INTERVAL);
#endif
    node = node_fixture();
    node.slots[1].slot_code = 1U;
    assert(tecla_gateway_manifest_config_build(&node, manifest, assignment,
        &config) == TECLA_GATEWAY_MANIFEST_CONFIG_DUPLICATE_SLOT);
    memset(assignment, 0, sizeof(assignment));
    assert(tecla_gateway_manifest_config_build(&node, manifest, assignment,
        &config) == TECLA_GATEWAY_MANIFEST_CONFIG_INVALID_HASH);

    node = node_fixture();
    node.slot_count = 6U;
    for (uint8_t i = 0U; i < 4U; ++i)
        node.slots[2U + i] = (tecla_gateway_manifest_slot_view_t){
            (uint8_t)(0x10U + i), TECLA_GATEWAY_ADMIN_MAINTENANCE};
    memset(assignment, 0x52, sizeof(assignment));
    assert(tecla_gateway_manifest_config_build(&node, manifest, assignment,
        &config) == TECLA_GATEWAY_MANIFEST_CONFIG_OK);
    assert(config.slot_count == 6U && config.slots[2].slot_code == 0x10U &&
           config.slots[5].slot_code == 0x13U);
    assert(config.slots[2].enabled == 1U &&
           config.slots[2].estado_administrativo == 3U);
    puts("PASS gateway_manifest_config_builder_modes_slots_and_bounds");
    return 0;
}
