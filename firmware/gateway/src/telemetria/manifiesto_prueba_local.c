#include "manifiesto_prueba_local.h"

#include <stdio.h>
#include <string.h>

static const uint8_t test_manifest_revision[32] = {
    0x90U, 0xA6U, 0x44U, 0xC5U, 0x2EU, 0xFEU, 0x3EU, 0x84U,
    0x9EU, 0xEFU, 0xF2U, 0x6CU, 0xCBU, 0x3AU, 0xF4U, 0x04U,
    0x6BU, 0xA7U, 0x93U, 0xE8U, 0x04U, 0xC1U, 0x83U, 0xC4U,
    0xB2U, 0x48U, 0x1EU, 0x9CU, 0x3CU, 0xFEU, 0x65U, 0x2BU,
};

static const uint8_t test_assignment_revision[32] = {
    0x64U, 0x9BU, 0xF7U, 0x6BU, 0x5EU, 0x50U, 0xDDU, 0xBFU,
    0x93U, 0xA8U, 0x31U, 0x79U, 0xD4U, 0xA9U, 0xA4U, 0x67U,
    0xC7U, 0x5CU, 0x62U, 0x6FU, 0x07U, 0x10U, 0x7DU, 0xA1U,
    0xC9U, 0x41U, 0x90U, 0x0DU, 0x70U, 0x63U, 0x36U, 0xF3U,
};

static bool binding_valid(const tecla_wire_v3_binding_t *binding)
{
    if (binding == NULL || (binding->firmware_node_id != 2U &&
            binding->firmware_node_id != 4U) ||
        (binding->mac[0] & 1U) != 0U) return false;
    uint8_t combined = 0U;
    for (size_t i = 0U; i < sizeof(binding->mac); ++i)
        combined |= binding->mac[i];
    return combined != 0U;
}

static bool add_sensor(tecla_gateway_telemetry_node_map_t *node,
                       tecla_gateway_local_manifest_node_t *local_node,
                       uint8_t slot_code, uint32_t sensor_id,
                       uint8_t first_measurement, uint32_t first_type_id,
                       uint8_t second_measurement, uint32_t second_type_id)
{
    if (node == NULL || local_node == NULL || sensor_id == 0U ||
        node->sensor_count >= TECLA_GATEWAY_TELEMETRY_MAX_SENSORS ||
        local_node->sensor_count >= TECLA_LOCAL_SERVER_MAX_ASSIGNED_SENSORS)
        return false;

    tecla_gateway_telemetry_sensor_map_t *sensor =
        &node->sensors[node->sensor_count++];
    sensor->sensor_id = sensor_id;
    sensor->slot_code = slot_code;
    sensor->administrative_state = TECLA_GATEWAY_ADMIN_OPERATIONAL;
    if (first_measurement > 0U && first_measurement <=
            TECLA_GATEWAY_TELEMETRY_MAX_MEASUREMENTS)
        sensor->tipo_dato_ids[first_measurement] = first_type_id;
    if (second_measurement > 0U && second_measurement <=
            TECLA_GATEWAY_TELEMETRY_MAX_MEASUREMENTS)
        sensor->tipo_dato_ids[second_measurement] = second_type_id;

    tecla_gateway_local_manifest_sensor_t *local_sensor =
        &local_node->sensors[local_node->sensor_count++];
    local_sensor->sensor_id = sensor_id;
    local_sensor->wire_slot_code = slot_code;
    snprintf(local_sensor->administrative_state,
        sizeof(local_sensor->administrative_state), "OPERATIVO");
    return tecla_gateway_telemetry_slot_identity(slot_code,
        local_sensor->sensor_firmware_id,
        sizeof(local_sensor->sensor_firmware_id));
}

bool tecla_gateway_test_local_manifest_build(
    const tecla_wire_v3_binding_t *bindings,
    uint8_t binding_count,
    tecla_gateway_registry_snapshot_t *registry_out,
    tecla_gateway_telemetry_manifest_t *manifest_out,
    tecla_gateway_local_manifest_node_t *local_nodes_out)
{
    if (bindings == NULL || binding_count != 2U || registry_out == NULL ||
        manifest_out == NULL || local_nodes_out == NULL)
        return false;

    bool found_node_2 = false;
    bool found_node_4 = false;
    for (uint8_t i = 0U; i < binding_count; ++i) {
        const tecla_wire_v3_binding_t *binding = &bindings[i];
        if (!binding_valid(binding)) return false;
        if (binding->firmware_node_id == 2U) found_node_2 = true;
        if (binding->firmware_node_id == 4U) found_node_4 = true;
        for (uint8_t j = 0U; j < i; ++j) {
            if (bindings[j].firmware_node_id == binding->firmware_node_id ||
                memcmp(bindings[j].mac, binding->mac, sizeof(binding->mac)) == 0)
                return false;
        }
    }
    if (!found_node_2 || !found_node_4) return false;

    memset(registry_out, 0, sizeof(*registry_out));
    memset(manifest_out, 0, sizeof(*manifest_out));
    memset(local_nodes_out, 0,
        sizeof(*local_nodes_out) * TECLA_GATEWAY_REGISTRY_MAX_NODES);
    registry_out->node_count = binding_count;
    manifest_out->valid = true;
    manifest_out->node_count = binding_count;
    memcpy(registry_out->manifest_revision, test_manifest_revision, 32U);
    memcpy(registry_out->assignment_revision, test_assignment_revision, 32U);
    memcpy(manifest_out->manifest_revision, test_manifest_revision, 32U);
    memcpy(manifest_out->assignment_revision, test_assignment_revision, 32U);

    for (uint8_t i = 0U; i < binding_count; ++i) {
        const tecla_wire_v3_binding_t *binding = &bindings[i];
        registry_out->nodes[i] = *binding;
        tecla_gateway_telemetry_node_map_t *node = &manifest_out->nodes[i];
        tecla_gateway_local_manifest_node_t *local_node = &local_nodes_out[i];
        node->dispositivo_id = 92000U + binding->firmware_node_id;
        node->firmware_node_id = binding->firmware_node_id;
        node->sample_interval_seconds = 600U;
        node->administrative_state = TECLA_GATEWAY_ADMIN_OPERATIONAL;
        local_node->firmware_node_id = binding->firmware_node_id;
        local_node->sample_interval_seconds = 600U;
        local_node->management_poll_interval_seconds = 600U;
        snprintf(local_node->administrative_state,
            sizeof(local_node->administrative_state), "OPERATIVO");

        if (binding->firmware_node_id == 2U) {
            if (!add_sensor(node, local_node, TECLA_WIRE_V3_SLOT_DHT22_1,
                    92021U, TECLA_WIRE_V3_MEASUREMENT_TEMPERATURE_C, 1U,
                    TECLA_WIRE_V3_MEASUREMENT_RELATIVE_HUMIDITY_PERCENT, 2U) ||
                !add_sensor(node, local_node, TECLA_WIRE_V3_SLOT_VEML7700_1,
                    92022U, TECLA_WIRE_V3_MEASUREMENT_ILLUMINANCE_LUX, 4U,
                    0U, 0U)) return false;
        } else {
            const uint8_t soil_slots[4] = {
                TECLA_WIRE_V3_SLOT_SEN0193_A0,
                TECLA_WIRE_V3_SLOT_SEN0193_A1,
                TECLA_WIRE_V3_SLOT_SEN0193_A2,
                TECLA_WIRE_V3_SLOT_SEN0193_A3,
            };
            for (uint8_t soil = 0U; soil < 4U; ++soil) {
                if (!add_sensor(node, local_node, soil_slots[soil],
                        92042U + soil,
                        TECLA_WIRE_V3_MEASUREMENT_SOIL_MOISTURE_PERCENT, 6U,
                        0U, 0U)) return false;
            }
        }
    }
    return tecla_gateway_registry_validate(registry_out) ==
        TECLA_GATEWAY_REGISTRY_OK;
}
