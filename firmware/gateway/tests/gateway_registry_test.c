#include "gateway_registry.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static void test_snapshot_round_trip_and_corruption(void)
{
    tecla_gateway_registry_snapshot_t source = {0};
    source.node_count = 2U;
    for (size_t i = 0U; i < 32U; ++i) {
        source.manifest_revision[i] = (uint8_t)i;
        source.assignment_revision[i] = (uint8_t)(0xFFU - i);
    }
    source.nodes[0] = (tecla_wire_v3_binding_t){.firmware_node_id = 70001U,
        .mac = {0x24U,0x6FU,0x28U,0xAAU,0xBBU,0xCCU}};
    source.nodes[1] = (tecla_wire_v3_binding_t){.firmware_node_id = 70002U,
        .mac = {0x24U,0x6FU,0x28U,0xAAU,0xBBU,0xCDU}};
    uint8_t encoded[TECLA_GATEWAY_REGISTRY_SNAPSHOT_SIZE];
    assert(tecla_gateway_registry_encode(&source, encoded) == TECLA_GATEWAY_REGISTRY_OK);
    assert(memcmp(encoded, "TGR1", 4U) == 0 && encoded[4] == 1U && encoded[5] == 2U);
    tecla_gateway_registry_snapshot_t decoded = {0};
    assert(tecla_gateway_registry_decode(encoded, sizeof(encoded), &decoded) == TECLA_GATEWAY_REGISTRY_OK);
    assert(tecla_gateway_registry_equal(&source, &decoded));
    encoded[88] ^= 0x01U;
    assert(tecla_gateway_registry_decode(encoded, sizeof(encoded), &decoded) == TECLA_GATEWAY_REGISTRY_BAD_CHECKSUM);
    assert(tecla_gateway_registry_decode(encoded, sizeof(encoded) - 1U, &decoded) == TECLA_GATEWAY_REGISTRY_BAD_FORMAT);
}

static void test_mac_validation_and_duplicate_bindings(void)
{
    uint8_t mac[6] = {0};
    assert(tecla_gateway_registry_parse_mac("24:6F:28:AA:BB:CC", mac));
    assert(tecla_gateway_registry_parse_mac("24:6f:28:aa:bb:cc", mac));
    assert(!tecla_gateway_registry_parse_mac("01:6F:28:AA:BB:CC", mac));
    assert(!tecla_gateway_registry_parse_mac("00:00:00:00:00:00", mac));
    assert(!tecla_gateway_registry_parse_mac("24-6F-28-AA-BB-CC", mac));

    tecla_gateway_registry_snapshot_t duplicate = {0};
    duplicate.node_count = 2U;
    duplicate.nodes[0] = (tecla_wire_v3_binding_t){.firmware_node_id = 7U,
        .mac = {0x02U,1U,2U,3U,4U,5U}};
    duplicate.nodes[1] = (tecla_wire_v3_binding_t){.firmware_node_id = 7U,
        .mac = {0x02U,1U,2U,3U,4U,6U}};
    assert(tecla_gateway_registry_validate(&duplicate) == TECLA_GATEWAY_REGISTRY_INVALID_SNAPSHOT);
    duplicate.nodes[1].firmware_node_id = 8U;
    memcpy(duplicate.nodes[1].mac, duplicate.nodes[0].mac, 6U);
    assert(tecla_gateway_registry_validate(&duplicate) == TECLA_GATEWAY_REGISTRY_INVALID_SNAPSHOT);
}

int main(void)
{
    test_snapshot_round_trip_and_corruption();
    test_mac_validation_and_duplicate_bindings();
    puts("PASS gateway_manifest_binding_snapshot_validation");
    return 0;
}
