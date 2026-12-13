#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "puente_telemetria.h"

static void make_manifest(tecla_gateway_telemetry_manifest_t *manifest)
{
    memset(manifest, 0, sizeof(*manifest));
    manifest->valid = true;
    memset(manifest->manifest_revision, 0xA1, sizeof(manifest->manifest_revision));
    memset(manifest->assignment_revision, 0xB2, sizeof(manifest->assignment_revision));
    manifest->node_count = 1U;
    tecla_gateway_telemetry_node_map_t *node = &manifest->nodes[0];
    node->dispositivo_id = 42U;
    node->firmware_node_id = 70001U;
    node->sample_interval_seconds = 600U;
    node->administrative_state = TECLA_GATEWAY_ADMIN_OPERATIONAL;
    node->sensor_count = 2U;
    node->sensors[0].sensor_id = 81U;
    node->sensors[0].slot_code = 0x01U;
    node->sensors[0].administrative_state = TECLA_GATEWAY_ADMIN_OPERATIONAL;
    node->sensors[0].tipo_dato_ids[1] = 1U;
    node->sensors[0].tipo_dato_ids[2] = 2U;
    node->sensors[1].sensor_id = 82U;
    node->sensors[1].slot_code = 0x02U;
    node->sensors[1].administrative_state = TECLA_GATEWAY_ADMIN_OPERATIONAL;
    node->sensors[1].tipo_dato_ids[7] = 4U;
}

static void make_header_and_telemetry(tecla_wire_v3_header_t *header,
                                      tecla_wire_v3_telemetry_t *telemetry,
                                      const tecla_gateway_telemetry_manifest_t *manifest)
{
    memset(header, 0, sizeof(*header));
    memset(telemetry, 0, sizeof(*telemetry));
    header->firmware_node_id = 70001U;
    memset(header->boot_id, 0x19, sizeof(header->boot_id));
    header->boot_id[6] = (uint8_t)((header->boot_id[6] & 0x0fU) | 0x40U);
    header->boot_id[8] = (uint8_t)((header->boot_id[8] & 0x3fU) | 0x80U);
    header->seq = 9U;
    telemetry->effective_mode = 1U;
    telemetry->sample_interval_s = 600U;
    telemetry->sample_uptime_ms = 123456U;
    telemetry->battery_percent = 88U;
    telemetry->reading_count = 3U;
    memcpy(telemetry->manifest_revision, manifest->manifest_revision, 32U);
    memcpy(telemetry->assignment_revision, manifest->assignment_revision, 32U);
    telemetry->readings[0] = (tecla_wire_v3_reading_t){0x01U, 1U, 1U, 22.5f};
    telemetry->readings[1] = (tecla_wire_v3_reading_t){0x01U, 2U, 1U, 61.0f};
    telemetry->readings[2] = (tecla_wire_v3_reading_t){0x02U, 7U, 1U, 345.0f};
}

static void test_mapping_and_units(void)
{
    tecla_gateway_telemetry_manifest_t manifest;
    tecla_wire_v3_header_t header;
    tecla_wire_v3_telemetry_t telemetry;
    tecla_gateway_telemetry_api_batch_t batch;
    make_manifest(&manifest);
    make_header_and_telemetry(&header, &telemetry, &manifest);
    assert(tecla_gateway_telemetry_map_frame(&manifest, &header, &telemetry, &batch) ==
           TECLA_GATEWAY_TELEMETRY_MAP_OK);
    assert(batch.dispositivo_id == 42U && batch.firmware_node_id == 70001U);
    assert(batch.reading_count == 3U && batch.skipped_local_count == 0U);
    assert(batch.readings[0].sensor_id == 81U && batch.readings[0].tipo_dato_id == 1U);
    assert(strcmp(batch.readings[0].sensor_firmware_id, "dht22-1") == 0);
    assert(strcmp(batch.readings[0].unidad, "°C") == 0);
    assert(batch.readings[2].sensor_id == 82U && batch.readings[2].tipo_dato_id == 4U);
    assert(strcmp(batch.readings[2].sensor_firmware_id, "veml7700-1") == 0);
    assert(tecla_gateway_telemetry_measurement_code_from_catalog("Temperatura", "°C") == 1U);
    assert(tecla_gateway_telemetry_measurement_code_from_catalog("Iluminancia", "lux") == 7U);
    assert(tecla_gateway_telemetry_measurement_code_from_catalog("temperatura", "°C") == 0U);
    assert(tecla_gateway_telemetry_measurement_code_from_catalog("Temperatura", "F") == 0U);
}

static void test_experimental_soil_percent_maps_to_catalog_percent(void)
{
    tecla_gateway_telemetry_manifest_t manifest;
    tecla_wire_v3_header_t header;
    tecla_wire_v3_telemetry_t telemetry;
    tecla_gateway_telemetry_api_batch_t batch;
    make_manifest(&manifest);
    tecla_gateway_telemetry_node_map_t *node = &manifest.nodes[0];
    node->sensor_count = 3U;
    node->sensors[2].sensor_id = 83U;
    node->sensors[2].slot_code = TECLA_WIRE_V3_SLOT_SEN0193_A0;
    node->sensors[2].administrative_state = TECLA_GATEWAY_ADMIN_OPERATIONAL;
    node->sensors[2].tipo_dato_ids[
        TECLA_WIRE_V3_MEASUREMENT_SOIL_MOISTURE_PERCENT] = 3U;

    make_header_and_telemetry(&header, &telemetry, &manifest);
    telemetry.reading_count = 1U;
    telemetry.readings[0] = (tecla_wire_v3_reading_t){
        TECLA_WIRE_V3_SLOT_SEN0193_A0,
        TECLA_WIRE_V3_MEASUREMENT_SOIL_MOISTURE_PERCENT, 1U, 45.5f};

    assert(tecla_gateway_telemetry_map_frame(&manifest, &header, &telemetry,
        &batch) == TECLA_GATEWAY_TELEMETRY_MAP_OK);
    assert(batch.reading_count == 1U);
    assert(batch.readings[0].sensor_id == 83U &&
           batch.readings[0].tipo_dato_id == 3U);
    assert(batch.readings[0].measurement_code ==
           TECLA_WIRE_V3_MEASUREMENT_SOIL_MOISTURE_PERCENT);
    assert(strcmp(batch.readings[0].sensor_firmware_id, "sen0193-1") == 0);
    assert(strcmp(batch.readings[0].unidad, "%") == 0);
    assert(tecla_gateway_telemetry_measurement_code_from_catalog(
        "Humedad del sustrato", "%") ==
        TECLA_WIRE_V3_MEASUREMENT_SOIL_MOISTURE_PERCENT);

    char json[2048];
    size_t json_length = 0U;
    assert(tecla_gateway_telemetry_build_json(&batch, json, sizeof(json),
        &json_length));
    json[json_length] = '\0';
    assert(strstr(json, "\"dato\":45.5,\"unidad\":\"%\"") != NULL);
}

static void test_node4_four_soil_channels_map_to_registered_sensors(void)
{
    tecla_gateway_telemetry_manifest_t manifest;
    tecla_gateway_telemetry_manifest_t cached_manifest;
    tecla_wire_v3_header_t header;
    tecla_wire_v3_telemetry_t telemetry;
    tecla_gateway_telemetry_api_batch_t batch;
    bool cache_changed = false;
    static const uint8_t slots[] = {
        TECLA_WIRE_V3_SLOT_SEN0193_A0,
        TECLA_WIRE_V3_SLOT_SEN0193_A1,
        TECLA_WIRE_V3_SLOT_SEN0193_A2,
        TECLA_WIRE_V3_SLOT_SEN0193_A3,
    };
    static const float values[] = {0.0f, 100.0f, 100.0f, 0.0f};

    make_manifest(&manifest);
    tecla_gateway_telemetry_node_map_t *node = &manifest.nodes[0];
    node->dispositivo_id = 4U;
    node->firmware_node_id = 4U;
    node->sensor_count = 4U;
    for (uint8_t i = 0U; i < node->sensor_count; ++i) {
        node->sensors[i].sensor_id = 5U + i;
        node->sensors[i].slot_code = slots[i];
        node->sensors[i].administrative_state = TECLA_GATEWAY_ADMIN_OPERATIONAL;
        node->sensors[i].tipo_dato_ids[
            TECLA_WIRE_V3_MEASUREMENT_SOIL_MOISTURE_PERCENT] = 6U;
    }

    // Simula la copia NVS anterior: conserva sensores y revisiones, pero el
    // conteo quedó en cero antes de corregirse el parseo del manifiesto.
    cached_manifest = manifest;
    cached_manifest.nodes[0].sensor_count = 0U;
    assert(tecla_gateway_telemetry_manifest_refresh_same_revision(
        &cached_manifest, &manifest, &cache_changed));
    assert(cache_changed);
    assert(cached_manifest.nodes[0].sensor_count == 4U);
    assert(tecla_gateway_telemetry_manifest_refresh_same_revision(
        &cached_manifest, &manifest, &cache_changed));
    assert(!cache_changed);

    make_header_and_telemetry(&header, &telemetry, &manifest);
    header.firmware_node_id = 4U;
    telemetry.reading_count = 4U;
    for (uint8_t i = 0U; i < telemetry.reading_count; ++i) {
        telemetry.readings[i] = (tecla_wire_v3_reading_t){slots[i],
            TECLA_WIRE_V3_MEASUREMENT_SOIL_MOISTURE_PERCENT, 1U, values[i]};
    }

    assert(tecla_gateway_telemetry_map_frame(&manifest, &header, &telemetry,
        &batch) == TECLA_GATEWAY_TELEMETRY_MAP_OK);
    assert(batch.dispositivo_id == 4U && batch.firmware_node_id == 4U);
    assert(batch.reading_count == 4U);
    for (uint8_t i = 0U; i < batch.reading_count; ++i) {
        assert(batch.readings[i].sensor_id == 5U + i);
        assert(batch.readings[i].tipo_dato_id == 6U);
        assert(batch.readings[i].slot_code == slots[i]);
        assert(batch.readings[i].dato == values[i]);
        assert(strcmp(batch.readings[i].unidad, "%") == 0);
    }
    assert(tecla_gateway_telemetry_map_frame(&cached_manifest, &header,
        &telemetry, &batch) == TECLA_GATEWAY_TELEMETRY_MAP_OK);
    assert(batch.reading_count == 4U);
}

static void test_sensor_slot_registry_round_trip(void)
{
    char sensor_id[32] = {0};

    assert(tecla_gateway_telemetry_slot_code_for_identity("dht22-1") == 0x01U);
    assert(tecla_gateway_telemetry_slot_identity(0x01U, sensor_id, sizeof(sensor_id),
                                                  sizeof(sensor_id)));
    assert(strcmp(sensor_id, "dht22-1") == 0);

    assert(tecla_gateway_telemetry_slot_code_for_identity("veml7700-1") == 0x02U);
    assert(tecla_gateway_telemetry_slot_identity(0x02U, sensor_id, sizeof(sensor_id),
                                                  sizeof(sensor_id)));
    assert(strcmp(sensor_id, "veml7700-1") == 0);

    assert(tecla_gateway_telemetry_slot_code_for_identity("sen0193-1") == 0x10U);
    assert(tecla_gateway_telemetry_slot_identity(0x10U, sensor_id,
        sizeof(sensor_id)));
    assert(strcmp(sensor_id, "sen0193-1") == 0);
    assert(tecla_gateway_telemetry_slot_code_for_identity("sen0193-4") == 0x13U);
    assert(strcmp(tecla_gateway_telemetry_measurement_unit(
        TECLA_WIRE_V3_MEASUREMENT_DIAGNOSTIC_MILLIVOLTS), "mV") == 0);

    // El ID lógico identifica la ranura; los pines físicos pertenecen al firmware del nodo.
    assert(tecla_gateway_telemetry_slot_code_for_identity("DHT22-1") == 0U);
    assert(tecla_gateway_telemetry_slot_code_for_identity("sen0193-unknown") == 0U);
    assert(tecla_gateway_telemetry_slot_code_for_identity(NULL) == 0U);
    assert(!tecla_gateway_telemetry_slot_identity(0U, sensor_id, sizeof(sensor_id),
                                                   sizeof(sensor_id)));
    assert(!tecla_gateway_telemetry_slot_identity(0x01U, sensor_id, 4U));
}

static void test_diagnostic_millivolts_are_never_sent_to_api(void)
{
    tecla_gateway_telemetry_manifest_t manifest;
    tecla_wire_v3_header_t header;
    tecla_wire_v3_telemetry_t telemetry;
    tecla_gateway_telemetry_api_batch_t batch;
    make_manifest(&manifest);
    tecla_gateway_telemetry_node_map_t *node = &manifest.nodes[0];
    node->sensor_count = 3U;
    node->sensors[2].sensor_id = 83U;
    node->sensors[2].slot_code = 0x10U;
    node->sensors[2].administrative_state = TECLA_GATEWAY_ADMIN_MAINTENANCE;
    make_header_and_telemetry(&header, &telemetry, &manifest);
    telemetry.reading_count = 4U;
    telemetry.readings[3] = (tecla_wire_v3_reading_t){0x10U,
        TECLA_WIRE_V3_MEASUREMENT_DIAGNOSTIC_MILLIVOLTS, 1U, 2310.125f};
    assert(tecla_gateway_telemetry_map_frame(&manifest, &header, &telemetry,
        &batch) == TECLA_GATEWAY_TELEMETRY_MAP_OK);
    assert(batch.reading_count == 3U && batch.skipped_local_count == 1U);
    char json[2048];
    size_t json_length = 0U;
    assert(tecla_gateway_telemetry_build_json(&batch, json, sizeof(json),
        &json_length));
    json[json_length] = '\0';
    assert(strstr(json, "2310.125") == NULL);

    telemetry.reading_count = 1U;
    telemetry.readings[0] = (tecla_wire_v3_reading_t){0x10U,
        TECLA_WIRE_V3_MEASUREMENT_DIAGNOSTIC_MILLIVOLTS, 1U, 2310.125f};
    assert(tecla_gateway_telemetry_map_frame(&manifest, &header, &telemetry,
        &batch) == TECLA_GATEWAY_TELEMETRY_MAP_LOCAL_ONLY);
    assert(batch.reading_count == 0U && batch.skipped_local_count == 1U);
}

static void test_fail_closed_and_local_only(void)
{
    tecla_gateway_telemetry_manifest_t manifest;
    tecla_wire_v3_header_t header;
    tecla_wire_v3_telemetry_t telemetry;
    tecla_gateway_telemetry_api_batch_t batch;
    make_manifest(&manifest);
    make_header_and_telemetry(&header, &telemetry, &manifest);

    telemetry.manifest_revision[0] ^= 1U;
    assert(tecla_gateway_telemetry_map_frame(&manifest, &header, &telemetry, &batch) ==
           TECLA_GATEWAY_TELEMETRY_MAP_STALE_MANIFEST);
    memcpy(telemetry.manifest_revision, manifest.manifest_revision, 32U);

    telemetry.effective_mode = 3U;
    assert(tecla_gateway_telemetry_map_frame(&manifest, &header, &telemetry, &batch) ==
           TECLA_GATEWAY_TELEMETRY_MAP_LOCAL_ONLY);
    telemetry.effective_mode = 1U;
    telemetry.readings[0].sensor_health = 3U;
    telemetry.readings[1].sensor_health = 2U;
    telemetry.readings[2].sensor_health = 5U;
    assert(tecla_gateway_telemetry_map_frame(&manifest, &header, &telemetry, &batch) ==
           TECLA_GATEWAY_TELEMETRY_MAP_LOCAL_ONLY);
    assert(batch.skipped_local_count == 3U);

    telemetry.readings[0].sensor_health = 1U;
    telemetry.readings[0].slot_code = 0x55U;
    assert(tecla_gateway_telemetry_map_frame(&manifest, &header, &telemetry, &batch) ==
           TECLA_GATEWAY_TELEMETRY_MAP_UNKNOWN_SLOT);
    telemetry.readings[0].slot_code = 0x01U;
    telemetry.readings[0].measurement_code = 5U;
    assert(tecla_gateway_telemetry_map_frame(&manifest, &header, &telemetry, &batch) ==
           TECLA_GATEWAY_TELEMETRY_MAP_UNKNOWN_MEASUREMENT);
    telemetry.readings[0].measurement_code = 1U;
    telemetry.readings[0].value = 0.0f / 0.0f;
    assert(tecla_gateway_telemetry_map_frame(&manifest, &header, &telemetry, &batch) ==
           TECLA_GATEWAY_TELEMETRY_MAP_INVALID_VALUE);
    telemetry.readings[0].value = 22.5f;
    manifest.nodes[0].sensor_count = TECLA_GATEWAY_TELEMETRY_MAX_SENSORS + 1U;
    assert(tecla_gateway_telemetry_map_frame(&manifest, &header, &telemetry, &batch) ==
           TECLA_GATEWAY_TELEMETRY_MAP_INVALID_ARGUMENT);
}

static void test_duplicates_and_api_outcomes(void)
{
    tecla_gateway_telemetry_manifest_t manifest;
    tecla_wire_v3_header_t header;
    tecla_wire_v3_telemetry_t telemetry;
    tecla_gateway_telemetry_api_batch_t batch;
    make_manifest(&manifest);
    make_header_and_telemetry(&header, &telemetry, &manifest);
    telemetry.readings[1].slot_code = telemetry.readings[0].slot_code;
    telemetry.readings[1].measurement_code = telemetry.readings[0].measurement_code;
    assert(tecla_gateway_telemetry_map_frame(&manifest, &header, &telemetry, &batch) ==
           TECLA_GATEWAY_TELEMETRY_MAP_DUPLICATE_READING);

    make_header_and_telemetry(&header, &telemetry, &manifest);
    assert(tecla_gateway_telemetry_map_frame(&manifest, &header, &telemetry, &batch) ==
           TECLA_GATEWAY_TELEMETRY_MAP_OK);
    tecla_gateway_telemetry_item_outcome_t outcomes[3] = {
        {81U, 1U, TECLA_GATEWAY_ITEM_ACCEPTED, ""},
        {81U, 2U, TECLA_GATEWAY_ITEM_DUPLICATE, ""},
        {82U, 4U, TECLA_GATEWAY_ITEM_REJECTED, "invalid_value"},
    };
    assert(tecla_gateway_telemetry_outcomes_complete(&batch, outcomes, 3U));
    outcomes[2].sensor_id = 999U;
    assert(!tecla_gateway_telemetry_outcomes_complete(&batch, outcomes, 3U));
    outcomes[2].sensor_id = 81U;
    outcomes[2].tipo_dato_id = 1U;
    assert(!tecla_gateway_telemetry_outcomes_complete(&batch, outcomes, 3U));
    assert(!tecla_gateway_telemetry_outcomes_complete(&batch, outcomes, 2U));
}

static void test_exact_api_json_and_capacity(void)
{
    tecla_gateway_telemetry_manifest_t manifest;
    tecla_wire_v3_header_t header;
    tecla_wire_v3_telemetry_t telemetry;
    tecla_gateway_telemetry_api_batch_t batch;
    char json[2048];
    size_t json_length = 0U;
    make_manifest(&manifest);
    make_header_and_telemetry(&header, &telemetry, &manifest);
    assert(tecla_gateway_telemetry_map_frame(&manifest, &header, &telemetry, &batch) ==
           TECLA_GATEWAY_TELEMETRY_MAP_OK);
    assert(tecla_gateway_telemetry_build_json(&batch, json, sizeof(json), &json_length));
    json[json_length] = '\0';
    assert(strstr(json, "\"dispositivo_id\":42") != NULL);
    assert(strstr(json, "\"firmware_node_id\":70001") != NULL);
    assert(strstr(json, "\"boot_id\":\"19191919-1919-4919-9919-191919191919\"") != NULL);
    assert(strstr(json, "\"manifest_revision\":\"a1a1a1a1") != NULL);
    assert(strstr(json, "\"assignment_revision\":\"b2b2b2b2") != NULL);
    assert(strstr(json, "\"sensor_id\":81,\"sensor_firmware_id\":\"dht22-1\",\"tipo_dato_id\":1,\"dato\":22.5,\"unidad\":\"°C\"") != NULL);
    assert(strstr(json, "\"sensor_id\":82,\"sensor_firmware_id\":\"veml7700-1\",\"tipo_dato_id\":4,\"dato\":345,\"unidad\":\"lux\"") != NULL);
    assert(strstr(json, "\"canal\"") == NULL);
    assert(json_length == strlen(json));
    assert(!tecla_gateway_telemetry_build_json(&batch, json, 20U, &json_length));
    batch.sample_interval_seconds = 4U;
    assert(tecla_gateway_telemetry_build_json(&batch, json, sizeof(json), &json_length));
    json[json_length] = '\0';
    assert(strstr(json, "intervalo_lectura_segundos") == NULL);
    batch.sample_interval_seconds = 600U;
    strcpy(batch.readings[0].sensor_firmware_id, "other-slot");
    assert(!tecla_gateway_telemetry_build_json(&batch, json, sizeof(json), &json_length));
}

#if defined(_WIN32)
__declspec(dllexport)
#endif
int telemetry_bridge_test_run(void)
{
    test_mapping_and_units();
    test_experimental_soil_percent_maps_to_catalog_percent();
    test_node4_four_soil_channels_map_to_registered_sensors();
    test_sensor_slot_registry_round_trip();
    test_diagnostic_millivolts_are_never_sent_to_api();
    test_fail_closed_and_local_only();
    test_duplicates_and_api_outcomes();
    test_exact_api_json_and_capacity();
    puts("PASS gateway_v3_manifest_mapping_and_api_outcomes");
    return 0;
}

#if !defined(_WIN32)
int main(void)
{
    return telemetry_bridge_test_run();
}
#endif
