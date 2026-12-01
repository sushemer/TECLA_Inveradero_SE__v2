#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "gateway_manifest_cache.h"

static void make_cache(tecla_gateway_manifest_cache_t *cache)
{
    memset(cache, 0, sizeof(*cache));
    cache->gateway_id = 9U;
    cache->registry.node_count = 1U;
    memset(cache->registry.manifest_revision, 0xA1, 32U);
    memset(cache->registry.assignment_revision, 0xB2, 32U);
    cache->registry.nodes[0] = (tecla_wire_v3_binding_t){
        .firmware_node_id = 70001U,
        .mac = {0x24U, 0x6FU, 0x28U, 0xAAU, 0xBBU, 0xCCU}
    };
    cache->telemetry.valid = true;
    cache->telemetry.node_count = 1U;
    memcpy(cache->telemetry.manifest_revision,
           cache->registry.manifest_revision, 32U);
    memcpy(cache->telemetry.assignment_revision,
           cache->registry.assignment_revision, 32U);
    cache->management_poll_interval_seconds[0] = 1200U;

    tecla_gateway_telemetry_node_map_t *node = &cache->telemetry.nodes[0];
    node->dispositivo_id = 42U;
    node->firmware_node_id = 70001U;
    node->sample_interval_seconds = 600U;
    node->administrative_state = TECLA_GATEWAY_ADMIN_OPERATIONAL;
    node->sensor_count = 2U;
    node->sensors[0].sensor_id = 81U;
    node->sensors[0].slot_code = 1U;
    node->sensors[0].administrative_state = TECLA_GATEWAY_ADMIN_OPERATIONAL;
    node->sensors[0].tipo_dato_ids[1] = 1U;
    node->sensors[0].tipo_dato_ids[2] = 2U;
    node->sensors[0].tipo_dato_ids[3] = 3U;
    node->sensors[1].sensor_id = 82U;
    node->sensors[1].slot_code = 2U;
    node->sensors[1].administrative_state = TECLA_GATEWAY_ADMIN_MAINTENANCE;
    node->sensors[1].tipo_dato_ids[7] = 4U;
}

static void test_round_trip_and_gateway_binding(void)
{
    tecla_gateway_manifest_cache_t source;
    make_cache(&source);
    uint8_t encoded[TECLA_GATEWAY_MANIFEST_CACHE_SIZE];
    assert(tecla_gateway_manifest_cache_encode(&source, 9U, encoded) ==
           TECLA_GATEWAY_MANIFEST_CACHE_OK);
    assert(memcmp(encoded, "TGMC", 4U) == 0 && encoded[4] == 1U && encoded[5] == 1U);

    tecla_gateway_manifest_cache_t decoded = {0};
    assert(tecla_gateway_manifest_cache_decode(encoded, sizeof(encoded), 9U, &decoded) ==
           TECLA_GATEWAY_MANIFEST_CACHE_OK);
    assert(decoded.gateway_id == 9U);
    assert(tecla_gateway_registry_equal(&source.registry, &decoded.registry));
    assert(decoded.telemetry.valid && decoded.telemetry.node_count == 1U);
    assert(decoded.management_poll_interval_seconds[0] == 1200U);
    assert(decoded.telemetry.nodes[0].dispositivo_id == 42U);
    assert(decoded.telemetry.nodes[0].sample_interval_seconds == 600U);
    assert(decoded.telemetry.nodes[0].sensor_count == 2U);
    assert(decoded.telemetry.nodes[0].sensors[0].tipo_dato_ids[3] == 3U);
    assert(decoded.telemetry.nodes[0].sensors[1].administrative_state ==
           TECLA_GATEWAY_ADMIN_MAINTENANCE);
    char sensor_firmware_id[32];
    char channel[32];
    assert(tecla_gateway_telemetry_slot_identity(
        decoded.telemetry.nodes[0].sensors[0].slot_code,
        sensor_firmware_id, sizeof(sensor_firmware_id), channel, sizeof(channel)));
    assert(strcmp(sensor_firmware_id, "dht22-1") == 0);
    assert(strcmp(channel, "gpio4") == 0);

    tecla_gateway_manifest_cache_t untouched = {0};
    untouched.gateway_id = 1234U;
    assert(tecla_gateway_manifest_cache_decode(encoded, sizeof(encoded), 10U, &untouched) ==
           TECLA_GATEWAY_MANIFEST_CACHE_GATEWAY_MISMATCH);
    assert(untouched.gateway_id == 1234U);

    encoded[100U] ^= 1U;
    assert(tecla_gateway_manifest_cache_decode(encoded, sizeof(encoded), 9U, &decoded) ==
           TECLA_GATEWAY_MANIFEST_CACHE_BAD_CHECKSUM);
    assert(tecla_gateway_manifest_cache_decode(encoded, sizeof(encoded) - 1U, 9U, &decoded) ==
           TECLA_GATEWAY_MANIFEST_CACHE_BAD_FORMAT);

    assert(tecla_gateway_manifest_cache_encode(&source, 9U, encoded) ==
           TECLA_GATEWAY_MANIFEST_CACHE_OK);
    encoded[4] = 2U;
    assert(tecla_gateway_manifest_cache_decode(encoded, sizeof(encoded), 9U, &decoded) ==
           TECLA_GATEWAY_MANIFEST_CACHE_BAD_VERSION);
    assert(tecla_gateway_manifest_cache_encode(&source, 9U, encoded) ==
           TECLA_GATEWAY_MANIFEST_CACHE_OK);
    encoded[5] = (uint8_t)(TECLA_GATEWAY_MANIFEST_CACHE_MAX_NODES + 1U);
    assert(tecla_gateway_manifest_cache_decode(encoded, sizeof(encoded), 9U, &decoded) ==
           TECLA_GATEWAY_MANIFEST_CACHE_CAPACITY);
}

static void test_full_capacity_and_rejections(void)
{
    tecla_gateway_manifest_cache_t full;
    memset(&full, 0, sizeof(full));
    full.gateway_id = 5U;
    full.registry.node_count = TECLA_GATEWAY_MANIFEST_CACHE_MAX_NODES;
    full.telemetry.valid = true;
    full.telemetry.node_count = TECLA_GATEWAY_MANIFEST_CACHE_MAX_NODES;
    memset(full.registry.manifest_revision, 0x31, 32U);
    memset(full.registry.assignment_revision, 0x72, 32U);
    memcpy(full.telemetry.manifest_revision, full.registry.manifest_revision, 32U);
    memcpy(full.telemetry.assignment_revision, full.registry.assignment_revision, 32U);

    for (uint8_t i = 0U; i < TECLA_GATEWAY_MANIFEST_CACHE_MAX_NODES; ++i) {
        const uint32_t id = (uint32_t)100U + i;
        full.registry.nodes[i].firmware_node_id = id;
        full.registry.nodes[i].mac[0] = 0x02U;
        full.registry.nodes[i].mac[5] = (uint8_t)(i + 1U);
        full.management_poll_interval_seconds[i] = 3600U;
        tecla_gateway_telemetry_node_map_t *node = &full.telemetry.nodes[i];
        node->dispositivo_id = (uint32_t)200U + i;
        node->firmware_node_id = id;
        node->sample_interval_seconds = 600U;
        node->administrative_state = TECLA_GATEWAY_ADMIN_OPERATIONAL;
        node->sensor_count = TECLA_GATEWAY_MANIFEST_CACHE_MAX_SENSORS;
        for (uint8_t j = 0U; j < node->sensor_count; ++j) {
            node->sensors[j].sensor_id = (uint32_t)1000U + ((uint32_t)i * 8U) + j;
            node->sensors[j].slot_code = (uint8_t)(j + 1U);
            node->sensors[j].administrative_state = TECLA_GATEWAY_ADMIN_OPERATIONAL;
            node->sensors[j].tipo_dato_ids[1] = (uint32_t)1U + j;
        }
    }
    uint8_t encoded[TECLA_GATEWAY_MANIFEST_CACHE_SIZE];
    assert(tecla_gateway_manifest_cache_encode(&full, 5U, encoded) ==
           TECLA_GATEWAY_MANIFEST_CACHE_OK);
    tecla_gateway_manifest_cache_t decoded;
    assert(tecla_gateway_manifest_cache_decode(encoded, sizeof(encoded), 5U, &decoded) ==
           TECLA_GATEWAY_MANIFEST_CACHE_OK);
    assert(decoded.registry.node_count == TECLA_GATEWAY_MANIFEST_CACHE_MAX_NODES);
    assert(decoded.telemetry.nodes[9].sensor_count == TECLA_GATEWAY_MANIFEST_CACHE_MAX_SENSORS);

    assert(tecla_gateway_manifest_cache_encode(&full, 6U, encoded) ==
           TECLA_GATEWAY_MANIFEST_CACHE_GATEWAY_MISMATCH);
    full.telemetry.nodes[0].sensors[1].slot_code = full.telemetry.nodes[0].sensors[0].slot_code;
    assert(tecla_gateway_manifest_cache_encode(&full, 5U, encoded) ==
           TECLA_GATEWAY_MANIFEST_CACHE_INVALID_SNAPSHOT);
    full.telemetry.nodes[0].sensors[1].slot_code = 2U;
    full.telemetry.nodes[0].sample_interval_seconds = 0U;
    assert(tecla_gateway_manifest_cache_validate(&full, 5U) ==
           TECLA_GATEWAY_MANIFEST_CACHE_INVALID_SNAPSHOT);
    full.telemetry.nodes[0].sample_interval_seconds = 600U;
    full.telemetry.nodes[0].sensors[0].tipo_dato_ids[2] =
        full.telemetry.nodes[0].sensors[0].tipo_dato_ids[1];
    assert(tecla_gateway_manifest_cache_validate(&full, 5U) ==
           TECLA_GATEWAY_MANIFEST_CACHE_INVALID_SNAPSHOT);
    full.telemetry.nodes[0].sensors[0].tipo_dato_ids[2] = 0U;
    full.telemetry.nodes[1].dispositivo_id = full.telemetry.nodes[0].dispositivo_id;
    assert(tecla_gateway_manifest_cache_validate(&full, 5U) ==
           TECLA_GATEWAY_MANIFEST_CACHE_INVALID_SNAPSHOT);
}

int main(void)
{
    test_round_trip_and_gateway_binding();
    test_full_capacity_and_rejections();
    puts("PASS gateway_manifest_lkg_cache_roundtrip_validation_capacity");
    return 0;
}
