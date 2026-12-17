#include "cache_manifiesto_gateway.h"

#include <stdlib.h>
#include <string.h>

#define CACHE_HEADER_SIZE 76U
#define CACHE_NODE_SIZE 26U
// sensor_id(4) + slot(1) + estado(1) + 8 tipos de dato de 4 bytes = 38.
// La versión 1 usaba 34 y el código de medición 8 se encimaba con el sensor
// siguiente, por lo que la copia no se podía leer tras reiniciar.
#define CACHE_SENSOR_SIZE (6U + (TECLA_GATEWAY_TELEMETRY_MAX_MEASUREMENTS * 4U))
#define CACHE_FORMAT_VERSION 2U
#define CACHE_NODE_SENSOR_DATA_SIZE \
    (CACHE_NODE_SIZE + (TECLA_GATEWAY_MANIFEST_CACHE_MAX_SENSORS * CACHE_SENSOR_SIZE))
#define CACHE_CRC_OFFSET (TECLA_GATEWAY_MANIFEST_CACHE_SIZE - 4U)

_Static_assert(CACHE_HEADER_SIZE +
                   (TECLA_GATEWAY_MANIFEST_CACHE_MAX_NODES * CACHE_NODE_SENSOR_DATA_SIZE) + 4U ==
                   TECLA_GATEWAY_MANIFEST_CACHE_SIZE,
               "Manifest cache layout size mismatch");
_Static_assert(TECLA_GATEWAY_TELEMETRY_MAX_MEASUREMENTS == 8U,
               "Update the compact sensor map when measurement codes change");

static uint32_t read_le32(const uint8_t *data)
{
    return (uint32_t)data[0] | ((uint32_t)data[1] << 8) |
           ((uint32_t)data[2] << 16) | ((uint32_t)data[3] << 24);
}

static void write_le32(uint8_t *data, uint32_t value)
{
    data[0] = (uint8_t)value;
    data[1] = (uint8_t)(value >> 8);
    data[2] = (uint8_t)(value >> 16);
    data[3] = (uint8_t)(value >> 24);
}

static uint32_t crc32_ieee(const uint8_t *data, size_t length)
{
    uint32_t crc = UINT32_C(0xffffffff);
    for (size_t i = 0U; i < length; ++i) {
        crc ^= data[i];
        for (uint8_t bit = 0U; bit < 8U; ++bit) {
            const uint32_t mask = (uint32_t)-(int32_t)(crc & 1U);
            crc = (crc >> 1) ^ (UINT32_C(0xedb88320) & mask);
        }
    }
    return ~crc;
}

static bool hash_nonzero(const uint8_t hash[32])
{
    uint8_t bits = 0U;
    for (size_t i = 0U; i < 32U; ++i) bits |= hash[i];
    return bits != 0U;
}

static bool admin_state_valid(uint8_t state, bool sensor)
{
    if (state < TECLA_GATEWAY_ADMIN_OPERATIONAL ||
        state > TECLA_GATEWAY_ADMIN_FAULT) return false;
    return sensor || state != TECLA_GATEWAY_ADMIN_RETIRED;
}

tecla_gateway_manifest_cache_status_t tecla_gateway_manifest_cache_validate(
    const tecla_gateway_manifest_cache_t *cache, uint32_t expected_gateway_id)
{
    if (cache == NULL || expected_gateway_id == 0U)
        return TECLA_GATEWAY_MANIFEST_CACHE_INVALID_ARGUMENT;
    if (cache->gateway_id != expected_gateway_id)
        return TECLA_GATEWAY_MANIFEST_CACHE_GATEWAY_MISMATCH;
    if (tecla_gateway_registry_validate(&cache->registry) != TECLA_GATEWAY_REGISTRY_OK ||
        !cache->telemetry.valid ||
        cache->telemetry.node_count != cache->registry.node_count ||
        cache->telemetry.node_count > TECLA_GATEWAY_MANIFEST_CACHE_MAX_NODES ||
        !hash_nonzero(cache->registry.manifest_revision) ||
        !hash_nonzero(cache->registry.assignment_revision) ||
        memcmp(cache->registry.manifest_revision,
               cache->telemetry.manifest_revision, 32U) != 0 ||
        memcmp(cache->registry.assignment_revision,
               cache->telemetry.assignment_revision, 32U) != 0)
        return TECLA_GATEWAY_MANIFEST_CACHE_INVALID_SNAPSHOT;

    for (uint8_t i = 0U; i < cache->registry.node_count; ++i) {
        const tecla_gateway_telemetry_node_map_t *node = &cache->telemetry.nodes[i];
        if (cache->registry.nodes[i].firmware_node_id == 0U ||
            cache->registry.nodes[i].firmware_node_id != node->firmware_node_id ||
            node->dispositivo_id == 0U || node->firmware_node_id == 0U ||
            node->sensor_count > TECLA_GATEWAY_MANIFEST_CACHE_MAX_SENSORS ||
            node->sample_interval_seconds == 0U || node->sample_interval_seconds > 86400U ||
            cache->management_poll_interval_seconds[i] < 60U ||
            cache->management_poll_interval_seconds[i] > 86400U ||
            !admin_state_valid(node->administrative_state, false))
            return TECLA_GATEWAY_MANIFEST_CACHE_INVALID_SNAPSHOT;
        for (uint8_t prior_node = 0U; prior_node < i; ++prior_node)
            if (cache->telemetry.nodes[prior_node].dispositivo_id == node->dispositivo_id)
                return TECLA_GATEWAY_MANIFEST_CACHE_INVALID_SNAPSHOT;

        for (uint8_t j = 0U; j < node->sensor_count; ++j) {
            const tecla_gateway_telemetry_sensor_map_t *sensor = &node->sensors[j];
            if (sensor->sensor_id == 0U ||
                sensor->slot_code == UINT8_MAX ||
                !admin_state_valid(sensor->administrative_state, true) ||
                sensor->tipo_dato_ids[0] != 0U)
                return TECLA_GATEWAY_MANIFEST_CACHE_INVALID_SNAPSHOT;
            for (uint8_t prior_node = 0U; prior_node <= i; ++prior_node) {
                const tecla_gateway_telemetry_node_map_t *other_node =
                    &cache->telemetry.nodes[prior_node];
                const uint8_t limit = prior_node == i ? j : other_node->sensor_count;
                for (uint8_t prior_sensor = 0U; prior_sensor < limit; ++prior_sensor) {
                    const tecla_gateway_telemetry_sensor_map_t *other =
                        &other_node->sensors[prior_sensor];
                    if (other->sensor_id == sensor->sensor_id ||
                        (other_node->firmware_node_id == node->firmware_node_id &&
                         sensor->slot_code != 0U &&
                         other->slot_code == sensor->slot_code))
                        return TECLA_GATEWAY_MANIFEST_CACHE_INVALID_SNAPSHOT;
                }
            }
            for (uint8_t code = 1U; code <= TECLA_GATEWAY_TELEMETRY_MAX_MEASUREMENTS; ++code) {
                const uint32_t type_id = sensor->tipo_dato_ids[code];
                if (type_id == 0U) continue;
                for (uint8_t prior_code = 1U; prior_code < code; ++prior_code) {
                    if (sensor->tipo_dato_ids[prior_code] == type_id)
                        return TECLA_GATEWAY_MANIFEST_CACHE_INVALID_SNAPSHOT;
                }
            }
        }
    }
    return TECLA_GATEWAY_MANIFEST_CACHE_OK;
}

tecla_gateway_manifest_cache_status_t tecla_gateway_manifest_cache_encode(
    const tecla_gateway_manifest_cache_t *cache, uint32_t expected_gateway_id,
    uint8_t output[TECLA_GATEWAY_MANIFEST_CACHE_SIZE])
{
    if (output == NULL) return TECLA_GATEWAY_MANIFEST_CACHE_INVALID_ARGUMENT;
    const tecla_gateway_manifest_cache_status_t valid =
        tecla_gateway_manifest_cache_validate(cache, expected_gateway_id);
    if (valid != TECLA_GATEWAY_MANIFEST_CACHE_OK) return valid;

    memset(output, 0, TECLA_GATEWAY_MANIFEST_CACHE_SIZE);
    memcpy(output, "TGMC", 4U);
    output[4] = CACHE_FORMAT_VERSION;
    output[5] = cache->registry.node_count;
    write_le32(output + 8U, cache->gateway_id);
    memcpy(output + 12U, cache->registry.manifest_revision, 32U);
    memcpy(output + 44U, cache->registry.assignment_revision, 32U);

    for (uint8_t i = 0U; i < TECLA_GATEWAY_MANIFEST_CACHE_MAX_NODES; ++i) {
        uint8_t *node_out = output + CACHE_HEADER_SIZE +
            ((size_t)i * CACHE_NODE_SENSOR_DATA_SIZE);
        if (i >= cache->registry.node_count) continue;
        const tecla_gateway_telemetry_node_map_t *node = &cache->telemetry.nodes[i];
        write_le32(node_out, node->dispositivo_id);
        write_le32(node_out + 4U, node->firmware_node_id);
        write_le32(node_out + 8U, node->sample_interval_seconds);
        write_le32(node_out + 12U, cache->management_poll_interval_seconds[i]);
        node_out[16] = node->administrative_state;
        node_out[17] = node->sensor_count;
        memcpy(node_out + 20U, cache->registry.nodes[i].mac, 6U);
        for (uint8_t j = 0U; j < node->sensor_count; ++j) {
            const tecla_gateway_telemetry_sensor_map_t *sensor = &node->sensors[j];
            uint8_t *sensor_out = node_out + CACHE_NODE_SIZE +
                ((size_t)j * CACHE_SENSOR_SIZE);
            write_le32(sensor_out, sensor->sensor_id);
            sensor_out[4] = sensor->slot_code;
            sensor_out[5] = sensor->administrative_state;
            for (uint8_t code = 1U; code <= TECLA_GATEWAY_TELEMETRY_MAX_MEASUREMENTS; ++code)
                write_le32(sensor_out + 6U + ((size_t)(code - 1U) * 4U),
                           sensor->tipo_dato_ids[code]);
        }
    }
    write_le32(output + CACHE_CRC_OFFSET, crc32_ieee(output, CACHE_CRC_OFFSET));
    return TECLA_GATEWAY_MANIFEST_CACHE_OK;
}

tecla_gateway_manifest_cache_status_t tecla_gateway_manifest_cache_decode(
    const uint8_t *data, size_t length, uint32_t expected_gateway_id,
    tecla_gateway_manifest_cache_t *cache_out)
{
    if (data == NULL || cache_out == NULL || expected_gateway_id == 0U)
        return TECLA_GATEWAY_MANIFEST_CACHE_INVALID_ARGUMENT;
    if (length != TECLA_GATEWAY_MANIFEST_CACHE_SIZE)
        return TECLA_GATEWAY_MANIFEST_CACHE_BAD_FORMAT;
    if (memcmp(data, "TGMC", 4U) != 0) return TECLA_GATEWAY_MANIFEST_CACHE_BAD_FORMAT;
    if (data[4] != CACHE_FORMAT_VERSION) return TECLA_GATEWAY_MANIFEST_CACHE_BAD_VERSION;
    if (data[5] > TECLA_GATEWAY_MANIFEST_CACHE_MAX_NODES)
        return TECLA_GATEWAY_MANIFEST_CACHE_CAPACITY;
    if (data[6] != 0U || data[7] != 0U)
        return TECLA_GATEWAY_MANIFEST_CACHE_BAD_FORMAT;
    if (read_le32(data + 8U) != expected_gateway_id)
        return TECLA_GATEWAY_MANIFEST_CACHE_GATEWAY_MISMATCH;
    if (read_le32(data + CACHE_CRC_OFFSET) != crc32_ieee(data, CACHE_CRC_OFFSET))
        return TECLA_GATEWAY_MANIFEST_CACHE_BAD_CHECKSUM;

    tecla_gateway_manifest_cache_t *decoded = calloc(1U, sizeof(*decoded));
    if (decoded == NULL) return TECLA_GATEWAY_MANIFEST_CACHE_NO_MEMORY;
#define CACHE_DECODE_ERROR(status) do { free(decoded); return (status); } while (0)
    decoded->gateway_id = expected_gateway_id;
    decoded->registry.node_count = data[5];
    decoded->telemetry.node_count = data[5];
    decoded->telemetry.valid = true;
    memcpy(decoded->registry.manifest_revision, data + 12U, 32U);
    memcpy(decoded->registry.assignment_revision, data + 44U, 32U);
    memcpy(decoded->telemetry.manifest_revision, data + 12U, 32U);
    memcpy(decoded->telemetry.assignment_revision, data + 44U, 32U);

    for (uint8_t i = 0U; i < TECLA_GATEWAY_MANIFEST_CACHE_MAX_NODES; ++i) {
        const uint8_t *node_in = data + CACHE_HEADER_SIZE +
            ((size_t)i * CACHE_NODE_SENSOR_DATA_SIZE);
        if (i >= decoded->registry.node_count) {
            for (size_t byte = 0U; byte < CACHE_NODE_SENSOR_DATA_SIZE; ++byte)
                if (node_in[byte] != 0U) CACHE_DECODE_ERROR(TECLA_GATEWAY_MANIFEST_CACHE_BAD_FORMAT);
            continue;
        }
        if (node_in[18] != 0U || node_in[19] != 0U ||
            node_in[17] > TECLA_GATEWAY_MANIFEST_CACHE_MAX_SENSORS)
            CACHE_DECODE_ERROR(node_in[17] > TECLA_GATEWAY_MANIFEST_CACHE_MAX_SENSORS
                ? TECLA_GATEWAY_MANIFEST_CACHE_CAPACITY
                : TECLA_GATEWAY_MANIFEST_CACHE_BAD_FORMAT);
        tecla_gateway_telemetry_node_map_t *node = &decoded->telemetry.nodes[i];
        node->dispositivo_id = read_le32(node_in);
        node->firmware_node_id = read_le32(node_in + 4U);
        node->sample_interval_seconds = read_le32(node_in + 8U);
        decoded->management_poll_interval_seconds[i] = read_le32(node_in + 12U);
        node->administrative_state = node_in[16];
        node->sensor_count = node_in[17];
        decoded->registry.nodes[i].firmware_node_id = node->firmware_node_id;
        memcpy(decoded->registry.nodes[i].mac, node_in + 20U, 6U);
        for (uint8_t j = 0U; j < node->sensor_count; ++j) {
            const uint8_t *sensor_in = node_in + CACHE_NODE_SIZE +
                ((size_t)j * CACHE_SENSOR_SIZE);
            tecla_gateway_telemetry_sensor_map_t *sensor = &node->sensors[j];
            sensor->sensor_id = read_le32(sensor_in);
            sensor->slot_code = sensor_in[4];
            sensor->administrative_state = sensor_in[5];
            for (uint8_t code = 1U; code <= TECLA_GATEWAY_TELEMETRY_MAX_MEASUREMENTS; ++code)
                sensor->tipo_dato_ids[code] =
                    read_le32(sensor_in + 6U + ((size_t)(code - 1U) * 4U));
        }
        const size_t used_sensor_bytes = (size_t)node->sensor_count * CACHE_SENSOR_SIZE;
        for (size_t byte = CACHE_NODE_SIZE + used_sensor_bytes;
             byte < CACHE_NODE_SENSOR_DATA_SIZE; ++byte)
            if (node_in[byte] != 0U) CACHE_DECODE_ERROR(TECLA_GATEWAY_MANIFEST_CACHE_BAD_FORMAT);
    }
    const tecla_gateway_manifest_cache_status_t valid =
        tecla_gateway_manifest_cache_validate(decoded, expected_gateway_id);
    if (valid != TECLA_GATEWAY_MANIFEST_CACHE_OK) CACHE_DECODE_ERROR(valid);
    *cache_out = *decoded;
    free(decoded);
#undef CACHE_DECODE_ERROR
    return TECLA_GATEWAY_MANIFEST_CACHE_OK;
}
