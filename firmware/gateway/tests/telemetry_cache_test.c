#include "../src/diagnostics/telemetry_cache.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static tecla_gateway_cached_maintenance_reading_t reading_at(uint64_t time_us, uint8_t slot)
{
    tecla_gateway_cached_maintenance_reading_t r = {0};
    r.firmware_node_id = 6U;
    r.sensor_id = 91U;
    r.boot_id[0] = 0xA6U;
    r.seq = slot;
    r.captured_monotonic_us = time_us;
    r.node_mode = TECLA_CACHE_NODE_OPERATIVE;
    r.sensor_state = TECLA_CACHE_SENSOR_MAINTENANCE;
    r.slot_code = slot;
    r.measurement_code = 1U;
    r.sensor_health = 1U;
    r.value = 22.5f;
    r.manifest_revision[0] = 0x11U;
    r.assignment_revision[0] = 0x22U;
    return r;
}

int main(void)
{
    tecla_gateway_telemetry_cache_t cache;
    assert(tecla_gateway_telemetry_cache_init(&cache, 1000U) == TECLA_CACHE_OK);
    assert(tecla_gateway_telemetry_cache_init(&cache, 0U) == TECLA_CACHE_INVALID_ARGUMENT);
    assert(tecla_gateway_telemetry_cache_init(&cache, 1000U) == TECLA_CACHE_OK);

    tecla_gateway_cached_maintenance_reading_t r = reading_at(100U, 1U);
    assert(tecla_gateway_telemetry_cache_store_local_only(&cache, &r, 100U) == TECLA_CACHE_OK);
    tecla_gateway_cached_maintenance_reading_t output[TECLA_GATEWAY_TELEMETRY_CACHE_CAPACITY];
    uint8_t count = 0U;
    assert(tecla_gateway_telemetry_cache_snapshot(&cache, 1099U, output,
        TECLA_GATEWAY_TELEMETRY_CACHE_CAPACITY, &count) == TECLA_CACHE_OK);
    assert(count == 1U && output[0].slot_code == 1U && output[0].value == 22.5f);
    assert(output[0].manifest_revision[0] == 0x11U &&
           output[0].assignment_revision[0] == 0x22U);
    /* Reinitialization models gateway reboot: RAM-only readings disappear. */
    tecla_gateway_telemetry_cache_t restarted_cache;
    assert(tecla_gateway_telemetry_cache_init(&restarted_cache, 1000U) ==
           TECLA_CACHE_OK);
    uint8_t restarted_count = 0U;
    assert(tecla_gateway_telemetry_cache_snapshot(&restarted_cache, 1099U,
        output, TECLA_GATEWAY_TELEMETRY_CACHE_CAPACITY, &restarted_count) ==
        TECLA_CACHE_OK);
    assert(restarted_count == 0U);
    assert(tecla_gateway_telemetry_cache_store_local_only(&cache, &r, 1099U) ==
           TECLA_CACHE_DUPLICATE);
    assert(cache.duplicate_count == 1U && cache.count == 1U);
    r.value = 22.6f;
    assert(tecla_gateway_telemetry_cache_store_local_only(&cache, &r, 1099U) ==
           TECLA_CACHE_CONFLICT);
    assert(cache.conflicting_count == 1U && cache.count == 1U);
    r.value = 22.5f;

    r.sensor_state = TECLA_CACHE_SENSOR_OPERATIVE;
    assert(tecla_gateway_telemetry_cache_store_local_only(&cache, &r, 1099U) ==
           TECLA_CACHE_FILTERED);
    r.sensor_state = TECLA_CACHE_SENSOR_MAINTENANCE;
    r.node_mode = TECLA_CACHE_NODE_MAINTENANCE;
    assert(tecla_gateway_telemetry_cache_store_local_only(&cache, &r, 1099U) ==
           TECLA_CACHE_FILTERED);
    r.node_mode = TECLA_CACHE_NODE_INACTIVE;
    assert(tecla_gateway_telemetry_cache_store_local_only(&cache, &r, 1099U) ==
           TECLA_CACHE_FILTERED);
    assert(cache.filtered_count == 3U && cache.count == 1U);

    r = reading_at(1100U, 2U);
    r.value = NAN;
    assert(tecla_gateway_telemetry_cache_store_local_only(&cache, &r, 1100U) ==
           TECLA_CACHE_INVALID_READING);
    r.value = 23.0f;
    r.captured_monotonic_us = 1101U;
    assert(tecla_gateway_telemetry_cache_store_local_only(&cache, &r, 1100U) ==
           TECLA_CACHE_INVALID_READING);
    r.captured_monotonic_us = 50U;
    assert(tecla_gateway_telemetry_cache_store_local_only(&cache, &r, 1100U) ==
           TECLA_CACHE_EXPIRED);

    /* Expiry is inclusive at the configured age and frees capacity. */
    assert(tecla_gateway_telemetry_cache_snapshot(&cache, 1100U, output,
        TECLA_GATEWAY_TELEMETRY_CACHE_CAPACITY, &count) == TECLA_CACHE_OK);
    assert(count == 0U);

    for (uint8_t i = 1U; i <= TECLA_GATEWAY_TELEMETRY_CACHE_CAPACITY; ++i) {
        r = reading_at(2000U, i);
        assert(tecla_gateway_telemetry_cache_store_local_only(&cache, &r, 2000U) ==
               TECLA_CACHE_OK);
    }
    r = reading_at(2000U, 1U);
    r.seq = 100U;
    assert(tecla_gateway_telemetry_cache_store_local_only(&cache, &r, 2000U) ==
           TECLA_CACHE_FULL);
    assert(cache.count == TECLA_GATEWAY_TELEMETRY_CACHE_CAPACITY &&
           cache.overflow_count == 1U);
    count = 0U;
    assert(tecla_gateway_telemetry_cache_snapshot(&cache, 2000U, output, 1U,
        &count) == TECLA_CACHE_BUFFER_TOO_SMALL);
    assert(count == TECLA_GATEWAY_TELEMETRY_CACHE_CAPACITY);
    assert(tecla_gateway_telemetry_cache_snapshot(&cache, 3000U, output,
        TECLA_GATEWAY_TELEMETRY_CACHE_CAPACITY, &count) == TECLA_CACHE_OK);
    assert(count == 0U);

    /* Exact manifest mapping admits only maintenance sensors from an
     * operational node; ordinary sensors stay out of this local-only cache. */
    assert(tecla_gateway_telemetry_cache_init(&cache, UINT64_C(10000000)) == TECLA_CACHE_OK);
    tecla_gateway_telemetry_manifest_t manifest = {0};
    manifest.valid = true;
    manifest.node_count = 1U;
    manifest.manifest_revision[0] = 0x31U;
    manifest.assignment_revision[0] = 0x42U;
    tecla_gateway_telemetry_node_map_t *node = &manifest.nodes[0];
    node->dispositivo_id = 101U;
    node->firmware_node_id = 6U;
    node->administrative_state = TECLA_GATEWAY_ADMIN_OPERATIONAL;
    node->sensor_count = 2U;
    node->sensors[0].sensor_id = 501U;
    node->sensors[0].slot_code = 1U;
    node->sensors[0].administrative_state = TECLA_GATEWAY_ADMIN_MAINTENANCE;
    node->sensors[0].tipo_dato_ids[1] = 1U;
    node->sensors[1].sensor_id = 502U;
    node->sensors[1].slot_code = 2U;
    node->sensors[1].administrative_state = TECLA_GATEWAY_ADMIN_OPERATIONAL;
    node->sensors[1].tipo_dato_ids[7] = 4U;
    tecla_wire_v3_header_t header = {0};
    header.firmware_node_id = 6U;
    header.seq = 8U;
    header.boot_id[0] = 0xA6U;
    tecla_wire_v3_telemetry_t telemetry = {0};
    telemetry.effective_mode = TECLA_CACHE_NODE_OPERATIVE;
    telemetry.reading_count = 2U;
    memcpy(telemetry.manifest_revision, manifest.manifest_revision, 32U);
    memcpy(telemetry.assignment_revision, manifest.assignment_revision, 32U);
    telemetry.readings[0].slot_code = 1U;
    telemetry.readings[0].measurement_code = 1U;
    telemetry.readings[0].sensor_health = 1U;
    telemetry.readings[0].value = 24.0f;
    telemetry.readings[1].slot_code = 2U;
    telemetry.readings[1].measurement_code = 7U;
    telemetry.readings[1].sensor_health = 1U;
    telemetry.readings[1].value = 320.0f;
    assert(tecla_gateway_telemetry_cache_store_frame(&cache, &manifest, &header,
        &telemetry, 500U, 500U) == TECLA_CACHE_OK);
    assert(tecla_gateway_telemetry_cache_snapshot(&cache, 500U, output,
        TECLA_GATEWAY_TELEMETRY_CACHE_CAPACITY, &count) == TECLA_CACHE_OK);
    assert(count == 1U && output[0].sensor_id == 501U &&
           output[0].slot_code == 1U && output[0].value == 24.0f);
    assert(tecla_gateway_telemetry_cache_store_frame(&cache, &manifest, &header,
        &telemetry, 501U, 501U) == TECLA_CACHE_OK);
    assert(cache.duplicate_count == 1U && cache.count == 1U);
    telemetry.manifest_revision[0] ^= 0x01U;
    assert(tecla_gateway_telemetry_cache_store_frame(&cache, &manifest, &header,
        &telemetry, 502U, 502U) == TECLA_CACHE_STALE_MANIFEST);
    telemetry.manifest_revision[0] ^= 0x01U;
    telemetry.effective_mode = TECLA_CACHE_NODE_MAINTENANCE;
    assert(tecla_gateway_telemetry_cache_store_frame(&cache, &manifest, &header,
        &telemetry, 503U, 503U) == TECLA_CACHE_FILTERED);

    puts("PASS local_maintenance_cache_filter_capacity_ttl_overflow_dedupe_manifest_restart");
    return 0;
}
