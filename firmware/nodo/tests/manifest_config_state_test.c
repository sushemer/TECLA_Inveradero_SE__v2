#include "../src/configuracion/manifest_config_state.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static tecla_wire_v3_capabilities_t capabilities(void)
{
    tecla_wire_v3_capabilities_t out = {0};
    out.slot_count = 2U;
    out.slots[0].slot_code = 1U;
    out.slots[0].measurement_count = 2U;
    out.slots[0].measurement_codes[0] = 1U;
    out.slots[0].measurement_codes[1] = 2U;
    out.slots[1].slot_code = 2U;
    out.slots[1].measurement_count = 1U;
    out.slots[1].measurement_codes[0] = 7U;
    out.slot_count = 6U;
    for (uint8_t i = 0U; i < 4U; ++i) {
        out.slots[2U + i].slot_code = (uint8_t)(0x10U + i);
        out.slots[2U + i].measurement_count = 1U;
        out.slots[2U + i].measurement_codes[0] =
            TECLA_WIRE_V3_MEASUREMENT_DIAGNOSTIC_MILLIVOLTS;
    }
    return out;
}

static tecla_wire_v3_manifest_config_t configuration(void)
{
    tecla_wire_v3_manifest_config_t out = {0};
    out.effective_mode = 1U;
    out.sample_interval_s = 1200U;
    out.management_poll_interval_s = 600U;
    out.slot_count = 2U;
    memset(out.manifest_revision, 0x11, sizeof(out.manifest_revision));
    memset(out.assignment_revision, 0x22, sizeof(out.assignment_revision));
    out.slots[0] = (tecla_wire_v3_slot_t){.slot_code=1U,
        .estado_administrativo=1U,.enabled=1U};
    out.slots[1] = (tecla_wire_v3_slot_t){.slot_code=2U,
        .estado_administrativo=1U,.enabled=1U};
    return out;
}

static const uint32_t TEST_FIRMWARE_NODE_ID = 70001U;

static void test_sample_interval_range(void)
{
    const tecla_wire_v3_capabilities_t caps = capabilities();
    tecla_wire_v3_manifest_config_t config = configuration();
    config.sample_interval_s = 30U;
    assert(tecla_node_manifest_validate(&config, &caps) == TECLA_NODE_MANIFEST_OK);
    config.sample_interval_s = 31U;
    assert(tecla_node_manifest_validate(&config, &caps) == TECLA_NODE_MANIFEST_OK);
    config.sample_interval_s = UINT16_MAX;
    assert(tecla_node_manifest_validate(&config, &caps) == TECLA_NODE_MANIFEST_OK);
    config.sample_interval_s = 29U;
    assert(tecla_node_manifest_validate(&config, &caps) == TECLA_NODE_MANIFEST_INVALID_CONFIG);
}

static void test_record_round_trip_and_runtime_apply(void)
{
    const tecla_wire_v3_capabilities_t caps = capabilities();
    tecla_wire_v3_manifest_config_t config = configuration();
    config.slots[1].estado_administrativo = 3U;
    uint8_t record[TECLA_NODE_MANIFEST_RECORD_SIZE];
    tecla_wire_v3_manifest_config_t decoded = {0};
    assert(tecla_node_manifest_encode_record(&config, &caps, TEST_FIRMWARE_NODE_ID,
        record) == TECLA_NODE_MANIFEST_OK);
    assert(tecla_node_manifest_decode_record(record, sizeof(record),
        TEST_FIRMWARE_NODE_ID, &caps, &decoded) ==
           TECLA_NODE_MANIFEST_OK);
    assert(decoded.effective_mode == config.effective_mode &&
           decoded.sample_interval_s == 1200U && decoded.slot_count == 2U &&
           memcmp(decoded.manifest_revision, config.manifest_revision, 32U) == 0 &&
           memcmp(decoded.assignment_revision, config.assignment_revision, 32U) == 0);
    assert(tecla_node_manifest_config_equal(&config, &decoded));
    decoded.slots[1].enabled = 0U;
    assert(!tecla_node_manifest_config_equal(&config, &decoded));
    decoded.slots[1].enabled = config.slots[1].enabled;

    tecla_configuracion_nodo_t runtime = {0};
    assert(tecla_node_manifest_apply_runtime(&decoded, &caps, &runtime) == TECLA_NODE_MANIFEST_OK);
    assert(runtime.intervalo_lectura_s == 1200U &&
           runtime.estado_operativo == TECLA_NODO_OPERATIVO &&
           (runtime.mascara_sensores_habilitados & TECLA_MASCARA_SENSOR(1U)) != 0U &&
           (runtime.mascara_sensores_habilitados & TECLA_MASCARA_SENSOR(6U)) != 0U);
}

static void test_corruption_version_and_capability_rejection(void)
{
    const tecla_wire_v3_capabilities_t caps = capabilities();
    tecla_wire_v3_manifest_config_t config = configuration();
    uint8_t record[TECLA_NODE_MANIFEST_RECORD_SIZE];
    tecla_wire_v3_manifest_config_t decoded = {0};
    assert(tecla_node_manifest_encode_record(&config, &caps, TEST_FIRMWARE_NODE_ID,
        record) == TECLA_NODE_MANIFEST_OK);
    record[10] ^= 0x80U;
    assert(tecla_node_manifest_decode_record(record, sizeof(record),
        TEST_FIRMWARE_NODE_ID, &caps, &decoded) ==
           TECLA_NODE_MANIFEST_BAD_CHECKSUM);
    assert(tecla_node_manifest_encode_record(&config, &caps, TEST_FIRMWARE_NODE_ID,
        record) == TECLA_NODE_MANIFEST_OK);
    record[4] = (uint8_t)(TECLA_NODE_MANIFEST_RECORD_VERSION + 1U);
    assert(tecla_node_manifest_decode_record(record, sizeof(record),
        TEST_FIRMWARE_NODE_ID, &caps, &decoded) ==
           TECLA_NODE_MANIFEST_BAD_VERSION);
    assert(tecla_node_manifest_encode_record(&config, &caps, TEST_FIRMWARE_NODE_ID,
        record) == TECLA_NODE_MANIFEST_OK);
    assert(tecla_node_manifest_decode_record(record, sizeof(record),
        TEST_FIRMWARE_NODE_ID + 1U, &caps, &decoded) ==
           TECLA_NODE_MANIFEST_IDENTITY_MISMATCH);
    config.slots[0].slot_code = 4U;
    assert(tecla_node_manifest_validate(&config, &caps) ==
           TECLA_NODE_MANIFEST_UNSUPPORTED_CAPABILITY);
    config = configuration();
    config.slots[1].slot_code = config.slots[0].slot_code;
    assert(tecla_node_manifest_validate(&config, &caps) ==
           TECLA_NODE_MANIFEST_INVALID_CONFIG);
}

static void test_inactive_skips_but_maintenance_enables_diagnostics(void)
{
    const tecla_wire_v3_capabilities_t caps = capabilities();
    tecla_wire_v3_manifest_config_t config = configuration();
    config.effective_mode = 2U;
    config.slots[0].enabled = 0U;
    config.slots[1].enabled = 0U;
    assert(tecla_node_manifest_validate(&config, &caps) == TECLA_NODE_MANIFEST_OK);
    tecla_configuracion_nodo_t runtime = {0};
    assert(tecla_node_manifest_apply_runtime(&config, &caps, &runtime) == TECLA_NODE_MANIFEST_OK);
    assert(runtime.estado_operativo == TECLA_NODO_INACTIVO &&
           runtime.mascara_sensores_habilitados == 0U);

    config.effective_mode = 1U;
    config.slot_count = 0U;
    assert(tecla_node_manifest_validate(&config, &caps) == TECLA_NODE_MANIFEST_OK);
    assert(tecla_node_manifest_apply_runtime(&config, &caps, &runtime) == TECLA_NODE_MANIFEST_OK);
    assert(runtime.estado_operativo == TECLA_NODO_OPERATIVO &&
           runtime.mascara_sensores_habilitados == 0U);

    config = configuration();
    config.slots[1].estado_administrativo = 3U;
    assert(tecla_node_manifest_validate(&config, &caps) == TECLA_NODE_MANIFEST_OK);
    assert(tecla_node_manifest_apply_runtime(&config, &caps, &runtime) == TECLA_NODE_MANIFEST_OK);
    assert((runtime.mascara_sensores_habilitados & TECLA_MASCARA_SENSOR(6U)) != 0U);

    config.effective_mode = 3U;
    config.slots[0].enabled = 1U;
    config.slots[0].estado_administrativo = 1U;
    config.slots[1].enabled = 1U;
    config.slots[1].estado_administrativo = 3U;
    assert(tecla_node_manifest_validate(&config, &caps) == TECLA_NODE_MANIFEST_OK);
    assert(tecla_node_manifest_apply_runtime(&config, &caps, &runtime) == TECLA_NODE_MANIFEST_OK);
    assert(runtime.estado_operativo == TECLA_NODO_EN_MANTENIMIENTO &&
           (runtime.mascara_sensores_habilitados & TECLA_MASCARA_SENSOR(1U)) != 0U &&
           (runtime.mascara_sensores_habilitados & TECLA_MASCARA_SENSOR(6U)) != 0U);
    config.slots[0].estado_administrativo = 2U;
    assert(tecla_node_manifest_validate(&config, &caps) == TECLA_NODE_MANIFEST_INVALID_CONFIG);
}

static void test_sen0193_slots_map_to_distinct_sensor_bits(void)
{
    tecla_wire_v3_capabilities_t caps = capabilities();
    tecla_wire_v3_manifest_config_t config = configuration();
    config.effective_mode = 3U;
    config.slot_count = 4U;
    for (uint8_t i = 0U; i < 4U; ++i) {
        config.slots[i] = (tecla_wire_v3_slot_t){
            .slot_code = (uint8_t)(0x10U + i),
            .estado_administrativo = 3U,
            .enabled = 1U,
        };
        caps.slots[2U + i] = (tecla_wire_v3_capability_t){
            .slot_code = (uint8_t)(0x10U + i),
            .measurement_count = 1U,
            .measurement_codes = {TECLA_WIRE_V3_MEASUREMENT_DIAGNOSTIC_MILLIVOLTS},
        };
    }
    tecla_configuracion_nodo_t runtime = {0};
    assert(tecla_node_manifest_apply_runtime(&config, &caps, &runtime) ==
           TECLA_NODE_MANIFEST_OK);
    assert(runtime.estado_operativo == TECLA_NODO_EN_MANTENIMIENTO);
    assert(runtime.mascara_sensores_habilitados ==
           ((1U << 1U) | (1U << 2U) | (1U << 3U) | (1U << 4U)));
}

int main(void)
{
    test_sample_interval_range();
    test_record_round_trip_and_runtime_apply();
    test_corruption_version_and_capability_rejection();
    test_inactive_skips_but_maintenance_enables_diagnostics();
    test_sen0193_slots_map_to_distinct_sensor_bits();
    puts("PASS node_manifest_config_record_validate_apply");
    return 0;
}
