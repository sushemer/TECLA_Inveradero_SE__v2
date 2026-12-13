#include "cache_telemetria.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

static bool uuid_nonzero(const uint8_t id[TECLA_GATEWAY_CACHE_ID_BYTES])
{
    uint8_t any = 0U;
    for (size_t i = 0U; i < TECLA_GATEWAY_CACHE_ID_BYTES; ++i) any |= id[i];
    return any != 0U;
}

static bool slot_measurement_supported(uint8_t slot, uint8_t measurement)
{
    if (slot == TECLA_WIRE_V3_SLOT_DHT22_1) return measurement == 1U || measurement == 2U;
    if (slot == TECLA_WIRE_V3_SLOT_VEML7700_1) return measurement == 7U;
    return slot >= TECLA_WIRE_V3_SLOT_SEN0193_A0 &&
        slot <= TECLA_WIRE_V3_SLOT_SEN0193_A3 &&
        (measurement == TECLA_WIRE_V3_MEASUREMENT_SOIL_MOISTURE_PERCENT ||
         measurement == TECLA_WIRE_V3_MEASUREMENT_DIAGNOSTIC_MILLIVOLTS);
}

static bool valid_reading(const tecla_gateway_cached_maintenance_reading_t *reading)
{
    bool value_in_range = true;
    if (reading->measurement_code ==
            TECLA_WIRE_V3_MEASUREMENT_DIAGNOSTIC_MILLIVOLTS) {
        value_in_range = reading->value >= 0.0f && reading->value < 4096.0f;
    } else if (reading->measurement_code ==
            TECLA_WIRE_V3_MEASUREMENT_SOIL_MOISTURE_PERCENT) {
        // En diagnóstico local, -1 indica que el nodo no pudo producir humedad.
        // Nunca aceptar ese marcador como una lectura FUNCIONANDO.
        value_in_range = reading->sensor_health == 1U
            ? reading->value >= 0.0f && reading->value <= 100.0f
            : reading->value == -1.0f;
    }
    return reading->firmware_node_id != 0U && reading->sensor_id != 0U &&
           uuid_nonzero(reading->boot_id) &&
           reading->seq != 0U && reading->seq != UINT32_MAX &&
           reading->slot_code != 0U && reading->slot_code != UINT8_MAX &&
           slot_measurement_supported(reading->slot_code, reading->measurement_code) &&
           value_in_range &&
           reading->sensor_health >= 1U && reading->sensor_health <= 5U &&
           isfinite(reading->value);
}

static bool same_sample_identity(const tecla_gateway_cached_maintenance_reading_t *left,
                                 const tecla_gateway_cached_maintenance_reading_t *right)
{
    return left->firmware_node_id == right->firmware_node_id &&
           memcmp(left->boot_id, right->boot_id, sizeof(left->boot_id)) == 0 &&
           left->seq == right->seq && left->slot_code == right->slot_code &&
           left->measurement_code == right->measurement_code;
}

static bool same_sample_payload(const tecla_gateway_cached_maintenance_reading_t *left,
                                const tecla_gateway_cached_maintenance_reading_t *right)
{
    return left->sensor_id == right->sensor_id &&
           left->node_mode == right->node_mode &&
           left->sensor_state == right->sensor_state &&
           left->sensor_health == right->sensor_health &&
           left->value == right->value &&
           memcmp(left->manifest_revision, right->manifest_revision,
                  sizeof(left->manifest_revision)) == 0 &&
           memcmp(left->assignment_revision, right->assignment_revision,
                  sizeof(left->assignment_revision)) == 0;
}

static bool expired(const tecla_gateway_cached_maintenance_reading_t *reading,
                    uint64_t now_us, uint64_t retention_us)
{
    return now_us < reading->captured_monotonic_us ||
           now_us - reading->captured_monotonic_us >= retention_us;
}

static void prune_expired(tecla_gateway_telemetry_cache_t *cache, uint64_t now_us)
{
    uint8_t write_index = 0U;
    for (uint8_t read_index = 0U; read_index < cache->count; ++read_index) {
        if (expired(&cache->entries[read_index], now_us, cache->retention_us)) continue;
        if (write_index != read_index) cache->entries[write_index] = cache->entries[read_index];
        write_index++;
    }
    for (uint8_t i = write_index; i < cache->count; ++i) {
        memset(&cache->entries[i], 0, sizeof(cache->entries[i]));
    }
    cache->count = write_index;
}

static void remove_entry_at(tecla_gateway_telemetry_cache_t *cache, uint8_t index)
{
    if (index >= cache->count) return;
    for (uint8_t i = index; (uint8_t)(i + 1U) < cache->count; ++i)
        cache->entries[i] = cache->entries[i + 1U];
    cache->count--;
    memset(&cache->entries[cache->count], 0, sizeof(cache->entries[cache->count]));
}

static uint8_t oldest_entry_index(const tecla_gateway_telemetry_cache_t *cache)
{
    uint8_t oldest = 0U;
    for (uint8_t i = 1U; i < cache->count; ++i) {
        if (cache->entries[i].captured_monotonic_us <
            cache->entries[oldest].captured_monotonic_us) oldest = i;
    }
    return oldest;
}

tecla_gateway_cache_status_t tecla_gateway_telemetry_cache_init(
    tecla_gateway_telemetry_cache_t *cache, uint64_t retention_us)
{
    if (cache == NULL || retention_us == 0U) return TECLA_CACHE_INVALID_ARGUMENT;
    memset(cache, 0, sizeof(*cache));
    cache->retention_us = retention_us;
    return TECLA_CACHE_OK;
}

tecla_gateway_cache_status_t tecla_gateway_telemetry_cache_store_local_only(
    tecla_gateway_telemetry_cache_t *cache,
    const tecla_gateway_cached_maintenance_reading_t *reading,
    uint64_t now_monotonic_us)
{
    if (cache == NULL || reading == NULL || cache->retention_us == 0U)
        return TECLA_CACHE_INVALID_ARGUMENT;
    prune_expired(cache, now_monotonic_us);
    const bool diagnostic_mode = reading->node_mode == TECLA_CACHE_NODE_MAINTENANCE &&
        (reading->sensor_state == TECLA_CACHE_SENSOR_OPERATIVE ||
         reading->sensor_state == TECLA_CACHE_SENSOR_MAINTENANCE);
    const bool maintenance_sensor = reading->node_mode == TECLA_CACHE_NODE_OPERATIVE &&
        reading->sensor_state == TECLA_CACHE_SENSOR_MAINTENANCE;
    const bool local_millivolt_diagnostic =
        reading->measurement_code == TECLA_WIRE_V3_MEASUREMENT_DIAGNOSTIC_MILLIVOLTS &&
        (reading->node_mode == TECLA_CACHE_NODE_OPERATIVE ||
         reading->node_mode == TECLA_CACHE_NODE_MAINTENANCE) &&
        (reading->sensor_state == TECLA_CACHE_SENSOR_OPERATIVE ||
         reading->sensor_state == TECLA_CACHE_SENSOR_MAINTENANCE);
    const bool local_invalid_soil_diagnostic =
        reading->measurement_code ==
            TECLA_WIRE_V3_MEASUREMENT_SOIL_MOISTURE_PERCENT &&
        reading->sensor_health != 1U && reading->value == -1.0f &&
        reading->node_mode == TECLA_CACHE_NODE_OPERATIVE &&
        reading->sensor_state == TECLA_CACHE_SENSOR_OPERATIVE;
    if (!diagnostic_mode && !maintenance_sensor && !local_millivolt_diagnostic &&
        !local_invalid_soil_diagnostic) {
        cache->filtered_count++;
        return TECLA_CACHE_FILTERED;
    }
    if (!valid_reading(reading)) return TECLA_CACHE_INVALID_READING;
    if (reading->captured_monotonic_us > now_monotonic_us)
        return TECLA_CACHE_INVALID_READING;
    if (expired(reading, now_monotonic_us, cache->retention_us))
        return TECLA_CACHE_EXPIRED;
    for (uint8_t i = 0U; i < cache->count; ++i) {
        if (!same_sample_identity(&cache->entries[i], reading)) continue;
        if (same_sample_payload(&cache->entries[i], reading)) {
            cache->duplicate_count++;
            return TECLA_CACHE_DUPLICATE;
        }
        cache->conflicting_count++;
        return TECLA_CACHE_CONFLICT;
    }
    if (cache->count >= TECLA_GATEWAY_TELEMETRY_CACHE_CAPACITY) {
        remove_entry_at(cache, oldest_entry_index(cache));
        cache->evicted_oldest_count++;
    }
    cache->entries[cache->count++] = *reading;
    return TECLA_CACHE_OK;
}

tecla_gateway_cache_status_t tecla_gateway_telemetry_cache_store_frame(
    tecla_gateway_telemetry_cache_t *cache,
    const tecla_gateway_telemetry_manifest_t *manifest,
    const tecla_wire_v3_header_t *header,
    const tecla_wire_v3_telemetry_t *telemetry,
    uint64_t captured_monotonic_us,
    uint64_t now_monotonic_us)
{
    if (cache == NULL || manifest == NULL || header == NULL || telemetry == NULL ||
        !manifest->valid || manifest->node_count > TECLA_GATEWAY_TELEMETRY_MAX_NODES ||
        telemetry->reading_count > TECLA_GATEWAY_TELEMETRY_MAX_READINGS ||
        cache->retention_us == 0U) return TECLA_CACHE_INVALID_ARGUMENT;
    if (header->firmware_node_id == 0U || header->seq == 0U ||
        header->seq == UINT32_MAX || !uuid_nonzero(header->boot_id))
        return TECLA_CACHE_INVALID_READING;
    if (memcmp(manifest->manifest_revision, telemetry->manifest_revision, 32U) != 0 ||
        memcmp(manifest->assignment_revision, telemetry->assignment_revision, 32U) != 0)
        return TECLA_CACHE_STALE_MANIFEST;

    const tecla_gateway_telemetry_node_map_t *node = NULL;
    for (uint8_t i = 0U; i < manifest->node_count; ++i) {
        if (manifest->nodes[i].firmware_node_id != header->firmware_node_id) continue;
        if (node != NULL) return TECLA_CACHE_UNMAPPED;
        node = &manifest->nodes[i];
    }
    if (node == NULL || node->sensor_count > TECLA_GATEWAY_TELEMETRY_MAX_SENSORS)
        return TECLA_CACHE_UNMAPPED;
    const bool node_mode_allowed =
        (telemetry->effective_mode == TECLA_CACHE_NODE_OPERATIVE &&
         node->administrative_state == TECLA_GATEWAY_ADMIN_OPERATIONAL) ||
        (telemetry->effective_mode == TECLA_CACHE_NODE_MAINTENANCE &&
         node->administrative_state == TECLA_GATEWAY_ADMIN_MAINTENANCE);
    if (!node_mode_allowed) {
        cache->filtered_count += telemetry->reading_count;
        return TECLA_CACHE_FILTERED;
    }

    uint8_t stored = 0U;
    uint8_t filtered = 0U;
    tecla_gateway_cache_status_t failure = TECLA_CACHE_OK;
    for (uint8_t i = 0U; i < telemetry->reading_count; ++i) {
        const tecla_wire_v3_reading_t *wire = &telemetry->readings[i];
        const tecla_gateway_telemetry_sensor_map_t *sensor = NULL;
        for (uint8_t j = 0U; j < node->sensor_count; ++j) {
            if (node->sensors[j].slot_code != wire->slot_code) continue;
            if (sensor != NULL) return TECLA_CACHE_UNMAPPED;
            sensor = &node->sensors[j];
        }
        const bool soil_slot = sensor != NULL &&
            wire->slot_code >= TECLA_WIRE_V3_SLOT_SEN0193_A0 &&
            wire->slot_code <= TECLA_WIRE_V3_SLOT_SEN0193_A3;
        const bool diagnostic_millivolts = soil_slot &&
            wire->measurement_code ==
                TECLA_WIRE_V3_MEASUREMENT_DIAGNOSTIC_MILLIVOLTS;
        const bool invalid_soil_status = soil_slot &&
            wire->measurement_code ==
                TECLA_WIRE_V3_MEASUREMENT_SOIL_MOISTURE_PERCENT &&
            wire->sensor_health != 1U && wire->value == -1.0f;
        if (sensor == NULL || sensor->sensor_id == 0U ||
            wire->measurement_code == 0U ||
            wire->measurement_code > TECLA_GATEWAY_TELEMETRY_MAX_MEASUREMENTS ||
            (!diagnostic_millivolts && !invalid_soil_status &&
             sensor->tipo_dato_ids[wire->measurement_code] == 0U)) {
            failure = TECLA_CACHE_UNMAPPED;
            continue;
        }
        const bool diagnostic_sensor =
            sensor->administrative_state == TECLA_GATEWAY_ADMIN_OPERATIONAL ||
            sensor->administrative_state == TECLA_GATEWAY_ADMIN_MAINTENANCE;
        const bool local_sensor_diagnostic =
            (diagnostic_millivolts || invalid_soil_status) &&
            (sensor->administrative_state == TECLA_GATEWAY_ADMIN_OPERATIONAL ||
             sensor->administrative_state == TECLA_GATEWAY_ADMIN_MAINTENANCE);
        if (!diagnostic_sensor ||
            (telemetry->effective_mode == TECLA_CACHE_NODE_OPERATIVE &&
             sensor->administrative_state != TECLA_GATEWAY_ADMIN_MAINTENANCE &&
             !local_sensor_diagnostic)) {
            filtered++;
            continue;
        }
        tecla_gateway_cached_maintenance_reading_t reading = {0};
        reading.firmware_node_id = header->firmware_node_id;
        reading.sensor_id = sensor->sensor_id;
        memcpy(reading.boot_id, header->boot_id, sizeof(reading.boot_id));
        reading.seq = header->seq;
        reading.captured_monotonic_us = captured_monotonic_us;
        reading.node_mode = telemetry->effective_mode;
        reading.sensor_state = sensor->administrative_state ==
            TECLA_GATEWAY_ADMIN_MAINTENANCE
                ? TECLA_CACHE_SENSOR_MAINTENANCE : TECLA_CACHE_SENSOR_OPERATIVE;
        reading.slot_code = wire->slot_code;
        reading.measurement_code = wire->measurement_code;
        reading.sensor_health = wire->sensor_health;
        reading.value = wire->value;
        memcpy(reading.manifest_revision, manifest->manifest_revision,
               sizeof(reading.manifest_revision));
        memcpy(reading.assignment_revision, manifest->assignment_revision,
               sizeof(reading.assignment_revision));
        const tecla_gateway_cache_status_t result =
            tecla_gateway_telemetry_cache_store_local_only(cache, &reading,
                                                           now_monotonic_us);
        if (result == TECLA_CACHE_OK || result == TECLA_CACHE_DUPLICATE) {
            stored++;
        } else if (result == TECLA_CACHE_FILTERED) {
            filtered++;
        } else if (result != TECLA_CACHE_EXPIRED) {
            failure = result;
        }
    }
    cache->filtered_count += filtered;
    if (failure != TECLA_CACHE_OK) return failure;
    if (stored != 0U) return TECLA_CACHE_OK;
    return filtered != 0U ? TECLA_CACHE_FILTERED : TECLA_CACHE_UNMAPPED;
}

tecla_gateway_cache_status_t tecla_gateway_telemetry_cache_snapshot(
    tecla_gateway_telemetry_cache_t *cache,
    uint64_t now_monotonic_us,
    tecla_gateway_cached_maintenance_reading_t *out,
    uint8_t out_capacity,
    uint8_t *count_out)
{
    if (cache == NULL || count_out == NULL || (out == NULL && out_capacity != 0U))
        return TECLA_CACHE_INVALID_ARGUMENT;
    prune_expired(cache, now_monotonic_us);
    *count_out = cache->count;
    if (out_capacity < cache->count) return TECLA_CACHE_BUFFER_TOO_SMALL;
    if (cache->count != 0U) memcpy(out, cache->entries,
                                   (size_t)cache->count * sizeof(cache->entries[0]));
    return TECLA_CACHE_OK;
}
