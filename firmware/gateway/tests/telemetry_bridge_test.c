#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "telemetry_bridge.h"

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
    assert(strcmp(batch.readings[0].canal, "gpio4") == 0);
    assert(strcmp(batch.readings[0].unidad, "°C") == 0);
    assert(batch.readings[2].sensor_id == 82U && batch.readings[2].tipo_dato_id == 4U);
    assert(strcmp(batch.readings[2].sensor_firmware_id, "veml7700-1") == 0);
    assert(strcmp(batch.readings[2].canal, "i2c0:0x10") == 0);
    assert(tecla_gateway_telemetry_measurement_code_from_catalog("Temperatura", "°C") == 1U);
    assert(tecla_gateway_telemetry_measurement_code_from_catalog("Iluminancia", "lux") == 7U);
    assert(tecla_gateway_telemetry_measurement_code_from_catalog("temperatura", "°C") == 0U);
    assert(tecla_gateway_telemetry_measurement_code_from_catalog("Temperatura", "F") == 0U);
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
        {81U, 1U, TECLA_GATEWAY_ITEM_ACCEPTED},
        {81U, 2U, TECLA_GATEWAY_ITEM_DUPLICATE},
        {82U, 4U, TECLA_GATEWAY_ITEM_REJECTED},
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
    assert(strstr(json, "\"sensor_id\":81,\"sensor_firmware_id\":\"dht22-1\",\"canal\":\"gpio4\",\"tipo_dato_id\":1,\"dato\":22.5,\"unidad\":\"°C\"") != NULL);
    assert(strstr(json, "\"sensor_id\":82,\"sensor_firmware_id\":\"veml7700-1\",\"canal\":\"i2c0:0x10\",\"tipo_dato_id\":4,\"dato\":345,\"unidad\":\"lux\"") != NULL);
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
