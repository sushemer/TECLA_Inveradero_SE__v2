#include "../../../firmware/gateway/src/diagnosticos/cache_telemetria.h"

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
    r.measurement_code = slot == TECLA_WIRE_V3_SLOT_VEML7700_1 ? 7U :
        (slot >= TECLA_WIRE_V3_SLOT_SEN0193_A0 &&
         slot <= TECLA_WIRE_V3_SLOT_SEN0193_A3
            ? TECLA_WIRE_V3_MEASUREMENT_DIAGNOSTIC_MILLIVOLTS : 1U);
    r.sensor_health = 1U;
    r.value = r.measurement_code ==
        TECLA_WIRE_V3_MEASUREMENT_DIAGNOSTIC_MILLIVOLTS ? 2300.0f : 22.5f;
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
    // Reinicializar representa el reinicio del gateway: las lecturas en RAM se pierden.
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
    r.seq = 2U;
    assert(tecla_gateway_telemetry_cache_store_local_only(&cache, &r, 1099U) ==
           TECLA_CACHE_OK);
    r.sensor_state = TECLA_CACHE_SENSOR_OPERATIVE;
    r.seq = 3U;
    assert(tecla_gateway_telemetry_cache_store_local_only(&cache, &r, 1099U) ==
           TECLA_CACHE_OK);
    r.node_mode = TECLA_CACHE_NODE_INACTIVE;
    assert(tecla_gateway_telemetry_cache_store_local_only(&cache, &r, 1099U) ==
           TECLA_CACHE_FILTERED);
    r.node_mode = TECLA_CACHE_NODE_MAINTENANCE;
    r.sensor_state = TECLA_CACHE_SENSOR_INACTIVE;
    assert(tecla_gateway_telemetry_cache_store_local_only(&cache, &r, 1099U) ==
           TECLA_CACHE_FILTERED);
    r.sensor_state = TECLA_CACHE_SENSOR_RETIRED;
    assert(tecla_gateway_telemetry_cache_store_local_only(&cache, &r, 1099U) ==
           TECLA_CACHE_FILTERED);
    assert(cache.filtered_count == 4U && cache.count == 3U);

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

    // Al llegar a la edad configurada, la lectura vence y libera espacio.
    assert(tecla_gateway_telemetry_cache_snapshot(&cache, 1100U, output,
        TECLA_GATEWAY_TELEMETRY_CACHE_CAPACITY, &count) == TECLA_CACHE_OK);
    assert(count == 0U);

    for (uint8_t i = 1U; i <= TECLA_GATEWAY_TELEMETRY_CACHE_CAPACITY; ++i) {
        // Se guardan fuera de orden: se debe retirar la más antigua por tiempo,
        // no simplemente la primera posición del arreglo.
        const uint64_t captured = i == 1U ? 2005U : (i == 2U ? 2002U : 2010U + i);
        r = reading_at(captured, TECLA_WIRE_V3_SLOT_DHT22_1);
        r.firmware_node_id = i;
        r.seq = i;
        assert(tecla_gateway_telemetry_cache_store_local_only(&cache, &r, 3000U) ==
               TECLA_CACHE_OK);
    }
    r = reading_at(3000U, TECLA_WIRE_V3_SLOT_DHT22_1);
    r.firmware_node_id = 999U;
    r.seq = 100U;
    assert(tecla_gateway_telemetry_cache_store_local_only(&cache, &r, 3000U) ==
           TECLA_CACHE_OK);
    assert(cache.count == TECLA_GATEWAY_TELEMETRY_CACHE_CAPACITY &&
           cache.evicted_oldest_count == 1U);
    count = 0U;
    assert(tecla_gateway_telemetry_cache_snapshot(&cache, 3000U, output,
        TECLA_GATEWAY_TELEMETRY_CACHE_CAPACITY, &count) == TECLA_CACHE_OK);
    assert(count == TECLA_GATEWAY_TELEMETRY_CACHE_CAPACITY);
    assert(output[0].firmware_node_id == 1U);
    assert(output[count - 1U].firmware_node_id == 999U);
    for (uint8_t i = 0U; i < count; ++i)
        assert(output[i].firmware_node_id != 2U);
    assert(cache.evicted_oldest_count == 1U);
    assert(tecla_gateway_telemetry_cache_snapshot(&cache, 13000U, output,
        TECLA_GATEWAY_TELEMETRY_CACHE_CAPACITY, &count) == TECLA_CACHE_OK);
    assert(count == 0U);

    // Un nodo operativo aporta solo sensores en mantenimiento. Un nodo en
    // mantenimiento aporta sensores operativos y en mantenimiento localmente.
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
    node->administrative_state = TECLA_GATEWAY_ADMIN_MAINTENANCE;
    header.seq = 9U;
    assert(tecla_gateway_telemetry_cache_store_frame(&cache, &manifest, &header,
        &telemetry, 503U, 503U) == TECLA_CACHE_OK);
    assert(tecla_gateway_telemetry_cache_snapshot(&cache, 503U, output,
        TECLA_GATEWAY_TELEMETRY_CACHE_CAPACITY, &count) == TECLA_CACHE_OK);
    assert(count == 3U);
    bool found_operative_sensor = false;
    for (uint8_t i = 0U; i < count; ++i) {
        if (output[i].sensor_id == 502U && output[i].node_mode ==
                TECLA_CACHE_NODE_MAINTENANCE && output[i].sensor_state ==
                TECLA_CACHE_SENSOR_OPERATIVE)
            found_operative_sensor = true;
    }
    assert(found_operative_sensor);
    node->sensors[0].administrative_state = TECLA_GATEWAY_ADMIN_INACTIVE;
    node->sensors[1].administrative_state = TECLA_GATEWAY_ADMIN_RETIRED;
    header.seq = 10U;
    assert(tecla_gateway_telemetry_cache_store_frame(&cache, &manifest, &header,
        &telemetry, 504U, 504U) == TECLA_CACHE_FILTERED);

    // El diagnóstico SEN0193 se conserva localmente sin ID de medición API.
    assert(tecla_gateway_telemetry_cache_init(&cache, UINT64_C(10000000)) ==
           TECLA_CACHE_OK);
    memset(&manifest, 0, sizeof(manifest));
    manifest.valid = true;
    manifest.node_count = 1U;
    manifest.manifest_revision[0] = 0x51U;
    manifest.assignment_revision[0] = 0x61U;
    node = &manifest.nodes[0];
    node->dispositivo_id = 101U;
    node->firmware_node_id = 6U;
    node->administrative_state = TECLA_GATEWAY_ADMIN_OPERATIONAL;
    node->sensor_count = 1U;
    node->sensors[0].sensor_id = 601U;
    node->sensors[0].slot_code = 0x10U;
    node->sensors[0].administrative_state = TECLA_GATEWAY_ADMIN_OPERATIONAL;
    memset(&header, 0, sizeof(header));
    header.firmware_node_id = 6U;
    header.seq = 11U;
    header.boot_id[0] = 0xB1U;
    memset(&telemetry, 0, sizeof(telemetry));
    telemetry.effective_mode = TECLA_CACHE_NODE_OPERATIVE;
    telemetry.reading_count = 1U;
    memcpy(telemetry.manifest_revision, manifest.manifest_revision, 32U);
    memcpy(telemetry.assignment_revision, manifest.assignment_revision, 32U);
    telemetry.readings[0].slot_code = 0x10U;
    telemetry.readings[0].measurement_code =
        TECLA_WIRE_V3_MEASUREMENT_DIAGNOSTIC_MILLIVOLTS;
    telemetry.readings[0].sensor_health = 1U;
    telemetry.readings[0].value = 2310.125f;
    assert(tecla_gateway_telemetry_cache_store_frame(&cache, &manifest, &header,
        &telemetry, 600U, 600U) == TECLA_CACHE_OK);
    assert(tecla_gateway_telemetry_cache_snapshot(&cache, 600U, output,
        TECLA_GATEWAY_TELEMETRY_CACHE_CAPACITY, &count) == TECLA_CACHE_OK);
    assert(count == 1U && output[0].sensor_id == 601U &&
           output[0].measurement_code ==
             TECLA_WIRE_V3_MEASUREMENT_DIAGNOSTIC_MILLIVOLTS &&
           output[0].value == 2310.125f);
    telemetry.readings[0].value = 4096.0f;
    header.seq++;
    assert(tecla_gateway_telemetry_cache_store_frame(&cache, &manifest, &header,
        &telemetry, 700U, 700U) == TECLA_CACHE_INVALID_READING);

    // Una ranura SEN0193 acepta el estado inválido con el centinela -1 local,
    // y acepta porcentaje solo si la salud del sensor es FUNCIONANDO.
    assert(tecla_gateway_telemetry_cache_init(&cache, UINT64_C(10000000)) ==
           TECLA_CACHE_OK);
    node->administrative_state = TECLA_GATEWAY_ADMIN_MAINTENANCE;
    node->sensors[0].tipo_dato_ids[
        TECLA_WIRE_V3_MEASUREMENT_SOIL_MOISTURE_PERCENT] = 9U;
    telemetry.effective_mode = TECLA_CACHE_NODE_MAINTENANCE;
    telemetry.readings[0].measurement_code =
        TECLA_WIRE_V3_MEASUREMENT_SOIL_MOISTURE_PERCENT;
    telemetry.readings[0].sensor_health = 3U;
    telemetry.readings[0].value = -1.0f;
    header.seq++;
    assert(tecla_gateway_telemetry_cache_store_frame(&cache, &manifest, &header,
        &telemetry, 800U, 800U) == TECLA_CACHE_OK);
    assert(tecla_gateway_telemetry_cache_snapshot(&cache, 800U, output,
        TECLA_GATEWAY_TELEMETRY_CACHE_CAPACITY, &count) == TECLA_CACHE_OK);
    assert(count == 1U && output[0].measurement_code ==
        TECLA_WIRE_V3_MEASUREMENT_SOIL_MOISTURE_PERCENT &&
        output[0].sensor_health == 3U && output[0].value == -1.0f);

    telemetry.readings[0].sensor_health = 1U;
    telemetry.readings[0].value = 57.25f;
    header.seq++;
    assert(tecla_gateway_telemetry_cache_store_frame(&cache, &manifest, &header,
        &telemetry, 900U, 900U) == TECLA_CACHE_OK);
    telemetry.readings[0].value = -1.0f;
    header.seq++;
    assert(tecla_gateway_telemetry_cache_store_frame(&cache, &manifest, &header,
        &telemetry, 1000U, 1000U) == TECLA_CACHE_INVALID_READING);
    telemetry.readings[0].sensor_health = 3U;
    telemetry.readings[0].value = 0.0f;
    header.seq++;
    assert(tecla_gateway_telemetry_cache_store_frame(&cache, &manifest, &header,
        &telemetry, 1100U, 1100U) == TECLA_CACHE_INVALID_READING);

    // En nodo operativo, SEN0193 inválido se conserva localmente aunque la API
    // aún no tenga tipo_dato_id; un valor real sin mapeo no se acepta.
    assert(tecla_gateway_telemetry_cache_init(&cache, UINT64_C(10000000)) ==
           TECLA_CACHE_OK);
    node->administrative_state = TECLA_GATEWAY_ADMIN_OPERATIONAL;
    node->sensors[0].administrative_state = TECLA_GATEWAY_ADMIN_OPERATIONAL;
    node->sensors[0].tipo_dato_ids[
        TECLA_WIRE_V3_MEASUREMENT_SOIL_MOISTURE_PERCENT] = 0U;
    telemetry.effective_mode = TECLA_CACHE_NODE_OPERATIVE;
    telemetry.readings[0].sensor_health = 3U;
    telemetry.readings[0].value = -1.0f;
    header.seq++;
    assert(tecla_gateway_telemetry_cache_store_frame(&cache, &manifest, &header,
        &telemetry, 1200U, 1200U) == TECLA_CACHE_OK);
    assert(tecla_gateway_telemetry_cache_snapshot(&cache, 1200U, output,
        TECLA_GATEWAY_TELEMETRY_CACHE_CAPACITY, &count) == TECLA_CACHE_OK);
    assert(count == 1U && output[0].sensor_id == 601U &&
           output[0].sensor_state == TECLA_CACHE_SENSOR_OPERATIVE &&
           output[0].sensor_health == 3U && output[0].value == -1.0f);
    telemetry.readings[0].sensor_health = 1U;
    telemetry.readings[0].value = 57.25f;
    header.seq++;
    assert(tecla_gateway_telemetry_cache_store_frame(&cache, &manifest, &header,
        &telemetry, 1300U, 1300U) == TECLA_CACHE_UNMAPPED);

    puts("PASS local_maintenance_cache_filter_capacity_ttl_overflow_dedupe_manifest_restart_invalid_soil_state");
    return 0;
}
