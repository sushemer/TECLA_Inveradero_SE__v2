#include "manifest_config_state.h"

#include <string.h>

#define RECORD_MAGIC_0 'T'
#define RECORD_MAGIC_1 'N'
#define RECORD_MAGIC_2 'M'
#define RECORD_MAGIC_3 'F'
#define RECORD_SCHEMA_VERSION TECLA_NODE_MANIFEST_RECORD_VERSION
#define RECORD_NODE_ID_OFFSET 5U
#define RECORD_PAYLOAD_OFFSET 9U
#define RECORD_CRC_OFFSET (TECLA_NODE_MANIFEST_RECORD_SIZE - 4U)

static uint16_t read_u16_le(const uint8_t *bytes)
{
    return (uint16_t)((uint16_t)bytes[0] | ((uint16_t)bytes[1] << 8U));
}

static uint32_t read_u32_le(const uint8_t *bytes)
{
    return (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8U) |
        ((uint32_t)bytes[2] << 16U) | ((uint32_t)bytes[3] << 24U);
}

static void write_u16_le(uint8_t *bytes, uint16_t value)
{
    bytes[0] = (uint8_t)value;
    bytes[1] = (uint8_t)(value >> 8U);
}

static void write_u32_le(uint8_t *bytes, uint32_t value)
{
    bytes[0] = (uint8_t)value;
    bytes[1] = (uint8_t)(value >> 8U);
    bytes[2] = (uint8_t)(value >> 16U);
    bytes[3] = (uint8_t)(value >> 24U);
}

static uint32_t crc32_ieee(const uint8_t *bytes, size_t length)
{
    uint32_t crc = UINT32_C(0xFFFFFFFF);
    for (size_t i = 0U; i < length; ++i) {
        crc ^= bytes[i];
        for (uint8_t bit = 0U; bit < 8U; ++bit)
            crc = (crc >> 1U) ^ ((crc & 1U) ? UINT32_C(0xEDB88320) : 0U);
    }
    return ~crc;
}

static bool hash_nonzero(const uint8_t hash[32])
{
    uint8_t combined = 0U;
    for (size_t i = 0U; i < 32U; ++i) combined |= hash[i];
    return combined != 0U;
}

static bool sample_interval_valid(uint16_t seconds)
{
    return seconds >= 30U;
}

static const tecla_wire_v3_capability_t *find_capability(
    const tecla_wire_v3_capabilities_t *capabilities, uint8_t slot_code)
{
    if (capabilities == NULL || capabilities->slot_count > TECLA_WIRE_V3_MAX_SLOTS)
        return NULL;
    const tecla_wire_v3_capability_t *found = NULL;
    for (uint8_t i = 0U; i < capabilities->slot_count; ++i) {
        if (capabilities->slots[i].slot_code != slot_code) continue;
        if (found != NULL) return NULL;
        found = &capabilities->slots[i];
    }
    return found;
}

bool tecla_node_manifest_config_equal(
    const tecla_wire_v3_manifest_config_t *left,
    const tecla_wire_v3_manifest_config_t *right)
{
    if (left == NULL || right == NULL ||
        left->slot_count > TECLA_WIRE_V3_MAX_SLOTS ||
        right->slot_count > TECLA_WIRE_V3_MAX_SLOTS ||
        left->effective_mode != right->effective_mode ||
        left->sample_interval_s != right->sample_interval_s ||
        left->management_poll_interval_s != right->management_poll_interval_s ||
        left->slot_count != right->slot_count ||
        memcmp(left->manifest_revision, right->manifest_revision, 32U) != 0 ||
        memcmp(left->assignment_revision, right->assignment_revision, 32U) != 0)
        return false;
    for (uint8_t i = 0U; i < left->slot_count; ++i) {
        if (left->slots[i].slot_code != right->slots[i].slot_code ||
            left->slots[i].estado_administrativo !=
                right->slots[i].estado_administrativo ||
            left->slots[i].enabled != right->slots[i].enabled)
            return false;
    }
    return true;
}

tecla_node_manifest_status_t tecla_node_manifest_validate(
    const tecla_wire_v3_manifest_config_t *configuration,
    const tecla_wire_v3_capabilities_t *compiled_capabilities)
{
    if (configuration == NULL || compiled_capabilities == NULL)
        return TECLA_NODE_MANIFEST_INVALID_ARGUMENT;
    if (configuration->effective_mode < 1U || configuration->effective_mode > 3U ||
        !sample_interval_valid(configuration->sample_interval_s) ||
        configuration->management_poll_interval_s < 60U ||
        configuration->management_poll_interval_s > 86400U ||
        configuration->slot_count > TECLA_WIRE_V3_MAX_SLOTS ||
        !hash_nonzero(configuration->manifest_revision) ||
        !hash_nonzero(configuration->assignment_revision))
        return TECLA_NODE_MANIFEST_INVALID_CONFIG;

    for (uint8_t i = 0U; i < configuration->slot_count; ++i) {
        const tecla_wire_v3_slot_t *slot = &configuration->slots[i];
        if (slot->slot_code == 0U || slot->estado_administrativo < 1U ||
            slot->estado_administrativo > 3U || slot->enabled > 1U ||
            (slot->enabled != 0U &&
             ((configuration->effective_mode != 1U &&
               configuration->effective_mode != 3U) ||
              slot->estado_administrativo == 2U)))
            return TECLA_NODE_MANIFEST_INVALID_CONFIG;
        for (uint8_t j = 0U; j < i; ++j)
            if (configuration->slots[j].slot_code == slot->slot_code)
                return TECLA_NODE_MANIFEST_INVALID_CONFIG;

        const tecla_wire_v3_capability_t *capability =
            find_capability(compiled_capabilities, slot->slot_code);
        if (capability == NULL || capability->measurement_count == 0U ||
            capability->measurement_count > TECLA_WIRE_V3_MAX_MEASUREMENTS)
            return TECLA_NODE_MANIFEST_UNSUPPORTED_CAPABILITY;
    }
    return TECLA_NODE_MANIFEST_OK;
}

tecla_node_manifest_status_t tecla_node_manifest_encode_record(
    const tecla_wire_v3_manifest_config_t *configuration,
    const tecla_wire_v3_capabilities_t *compiled_capabilities,
    uint32_t firmware_node_id,
    uint8_t record[TECLA_NODE_MANIFEST_RECORD_SIZE])
{
    if (record == NULL || firmware_node_id == 0U)
        return TECLA_NODE_MANIFEST_INVALID_ARGUMENT;
    const tecla_node_manifest_status_t status =
        tecla_node_manifest_validate(configuration, compiled_capabilities);
    if (status != TECLA_NODE_MANIFEST_OK) return status;

    memset(record, 0, TECLA_NODE_MANIFEST_RECORD_SIZE);
    record[0] = RECORD_MAGIC_0;
    record[1] = RECORD_MAGIC_1;
    record[2] = RECORD_MAGIC_2;
    record[3] = RECORD_MAGIC_3;
    record[4] = RECORD_SCHEMA_VERSION;
    write_u32_le(record + RECORD_NODE_ID_OFFSET, firmware_node_id);
    uint8_t *payload = record + RECORD_PAYLOAD_OFFSET;
    payload[0] = configuration->effective_mode;
    write_u16_le(payload + 1U, configuration->sample_interval_s);
    write_u32_le(payload + 3U, configuration->management_poll_interval_s);
    payload[7] = configuration->slot_count;
    memcpy(payload + 8U, configuration->manifest_revision, 32U);
    memcpy(payload + 40U, configuration->assignment_revision, 32U);
    for (uint8_t i = 0U; i < configuration->slot_count; ++i) {
        const size_t offset = 72U + (size_t)i * 3U;
        payload[offset] = configuration->slots[i].slot_code;
        payload[offset + 1U] = configuration->slots[i].estado_administrativo;
        payload[offset + 2U] = configuration->slots[i].enabled;
    }
    write_u32_le(record + RECORD_CRC_OFFSET,
                 crc32_ieee(record, RECORD_CRC_OFFSET));
    return TECLA_NODE_MANIFEST_OK;
}

tecla_node_manifest_status_t tecla_node_manifest_decode_record(
    const uint8_t *record, size_t record_length,
    uint32_t firmware_node_id,
    const tecla_wire_v3_capabilities_t *compiled_capabilities,
    tecla_wire_v3_manifest_config_t *configuration_out)
{
    if (record == NULL || firmware_node_id == 0U ||
        compiled_capabilities == NULL || configuration_out == NULL)
        return TECLA_NODE_MANIFEST_INVALID_ARGUMENT;
    if (record_length != TECLA_NODE_MANIFEST_RECORD_SIZE)
        return TECLA_NODE_MANIFEST_BAD_FORMAT;
    if (record[0] != RECORD_MAGIC_0 || record[1] != RECORD_MAGIC_1 ||
        record[2] != RECORD_MAGIC_2 || record[3] != RECORD_MAGIC_3)
        return TECLA_NODE_MANIFEST_BAD_FORMAT;
    if (record[4] != RECORD_SCHEMA_VERSION) return TECLA_NODE_MANIFEST_BAD_VERSION;
    if (read_u32_le(record + RECORD_NODE_ID_OFFSET) != firmware_node_id)
        return TECLA_NODE_MANIFEST_IDENTITY_MISMATCH;
    if (read_u32_le(record + RECORD_CRC_OFFSET) !=
        crc32_ieee(record, RECORD_CRC_OFFSET))
        return TECLA_NODE_MANIFEST_BAD_CHECKSUM;

    const uint8_t *payload = record + RECORD_PAYLOAD_OFFSET;
    tecla_wire_v3_manifest_config_t decoded = {0};
    decoded.effective_mode = payload[0];
    decoded.sample_interval_s = read_u16_le(payload + 1U);
    decoded.management_poll_interval_s = read_u32_le(payload + 3U);
    decoded.slot_count = payload[7];
    if (decoded.slot_count > TECLA_WIRE_V3_MAX_SLOTS)
        return TECLA_NODE_MANIFEST_BAD_FORMAT;
    memcpy(decoded.manifest_revision, payload + 8U, 32U);
    memcpy(decoded.assignment_revision, payload + 40U, 32U);
    for (uint8_t i = 0U; i < TECLA_WIRE_V3_MAX_SLOTS; ++i) {
        const size_t offset = 72U + (size_t)i * 3U;
        if (i >= decoded.slot_count &&
            (payload[offset] != 0U || payload[offset + 1U] != 0U ||
             payload[offset + 2U] != 0U))
            return TECLA_NODE_MANIFEST_BAD_FORMAT;
        decoded.slots[i].slot_code = payload[offset];
        decoded.slots[i].estado_administrativo = payload[offset + 1U];
        decoded.slots[i].enabled = payload[offset + 2U];
    }
    const tecla_node_manifest_status_t status =
        tecla_node_manifest_validate(&decoded, compiled_capabilities);
    if (status != TECLA_NODE_MANIFEST_OK) return status;
    *configuration_out = decoded;
    return TECLA_NODE_MANIFEST_OK;
}

tecla_node_manifest_status_t tecla_node_manifest_apply_runtime(
    const tecla_wire_v3_manifest_config_t *configuration,
    const tecla_wire_v3_capabilities_t *compiled_capabilities,
    tecla_configuracion_nodo_t *runtime_configuration)
{
    const tecla_node_manifest_status_t status =
        tecla_node_manifest_validate(configuration, compiled_capabilities);
    if (status != TECLA_NODE_MANIFEST_OK || runtime_configuration == NULL)
        return status == TECLA_NODE_MANIFEST_OK
            ? TECLA_NODE_MANIFEST_INVALID_ARGUMENT : status;

    uint8_t sensor_mask = 0U;
    uint8_t available_sensor_mask = 0U;
    for (uint8_t i = 0U; i < compiled_capabilities->slot_count; ++i) {
        if (compiled_capabilities->slots[i].slot_code ==
            TECLA_WIRE_V3_SLOT_DHT22_1)
            available_sensor_mask |= TECLA_MASCARA_SENSOR(1U); /* DHT22 */
        else if (compiled_capabilities->slots[i].slot_code ==
                 TECLA_WIRE_V3_SLOT_VEML7700_1)
            available_sensor_mask |= TECLA_MASCARA_SENSOR(6U); /* VEML7700 */
        else if (compiled_capabilities->slots[i].slot_code >=
                     TECLA_WIRE_V3_SLOT_SEN0193_A0 &&
                 compiled_capabilities->slots[i].slot_code <=
                     TECLA_WIRE_V3_SLOT_SEN0193_A3)
            available_sensor_mask |= TECLA_MASCARA_SENSOR(
                (uint8_t)(compiled_capabilities->slots[i].slot_code -
                          TECLA_WIRE_V3_SLOT_SEN0193_A0 + 2U));
    }
    for (uint8_t i = 0U; i < configuration->slot_count; ++i) {
        if (configuration->slots[i].enabled == 0U) continue;
        if (configuration->slots[i].slot_code == TECLA_WIRE_V3_SLOT_DHT22_1)
            sensor_mask |= TECLA_MASCARA_SENSOR(1U); /* DHT22 */
        else if (configuration->slots[i].slot_code ==
                 TECLA_WIRE_V3_SLOT_VEML7700_1)
            sensor_mask |= TECLA_MASCARA_SENSOR(6U); /* VEML7700 */
        else if (configuration->slots[i].slot_code >=
                     TECLA_WIRE_V3_SLOT_SEN0193_A0 &&
                 configuration->slots[i].slot_code <=
                     TECLA_WIRE_V3_SLOT_SEN0193_A3)
            sensor_mask |= TECLA_MASCARA_SENSOR(
                (uint8_t)(configuration->slots[i].slot_code -
                          TECLA_WIRE_V3_SLOT_SEN0193_A0 + 2U));
        else
            return TECLA_NODE_MANIFEST_UNSUPPORTED_CAPABILITY;
    }
    if ((sensor_mask & (uint8_t)~available_sensor_mask) != 0U)
        return TECLA_NODE_MANIFEST_UNSUPPORTED_CAPABILITY;

    runtime_configuration->intervalo_lectura_s = configuration->sample_interval_s;
    runtime_configuration->mascara_sensores_habilitados = sensor_mask;
    runtime_configuration->mascara_actuadores_habilitados = 0U;
    runtime_configuration->estado_operativo =
        configuration->effective_mode == 1U ? TECLA_NODO_OPERATIVO :
        (configuration->effective_mode == 2U ? TECLA_NODO_INACTIVO :
         TECLA_NODO_EN_MANTENIMIENTO);
    runtime_configuration->destinos_lectura = TECLA_DESTINO_PAGINA |
        TECLA_DESTINO_DIAGNOSTICO;
    return TECLA_NODE_MANIFEST_OK;
}

const char *tecla_node_manifest_status_name(tecla_node_manifest_status_t status)
{
    switch (status) {
    case TECLA_NODE_MANIFEST_OK: return "ok";
    case TECLA_NODE_MANIFEST_INVALID_ARGUMENT: return "invalid_argument";
    case TECLA_NODE_MANIFEST_INVALID_CONFIG: return "invalid_config";
    case TECLA_NODE_MANIFEST_UNSUPPORTED_CAPABILITY: return "unsupported_capability";
    case TECLA_NODE_MANIFEST_BAD_FORMAT: return "bad_format";
    case TECLA_NODE_MANIFEST_BAD_VERSION: return "bad_version";
    case TECLA_NODE_MANIFEST_BAD_CHECKSUM: return "bad_checksum";
    case TECLA_NODE_MANIFEST_IDENTITY_MISMATCH: return "identity_mismatch";
    default: return "unknown";
    }
}
