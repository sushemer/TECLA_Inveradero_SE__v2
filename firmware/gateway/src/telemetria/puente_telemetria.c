#include "puente_telemetria.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    uint8_t code;
    const char *name;
    const char *unit;
} measurement_definition_t;

typedef struct {
    uint8_t slot_code;
    const char *sensor_firmware_id;
} sensor_slot_definition_t;

static const measurement_definition_t measurements[] = {
    {1U, "Temperatura", "°C"},
    {2U, "Humedad", "%"},
    {3U, "VPD", "kPa"},
    {4U, "Humedad del sustrato", "%"},
    {5U, "Dióxido de carbono", "ppm"},
    {7U, "Iluminancia", "lux"},
    {TECLA_WIRE_V3_MEASUREMENT_DIAGNOSTIC_MILLIVOLTS,
     "Voltaje analógico de diagnóstico", "mV"},
};

// Mantiene juntas la ranura de radio y la identidad legible/API. Agregue una
// fila solo si el perfil del nodo puede producir mediciones para ese equipo.
static const sensor_slot_definition_t sensor_slots[] = {
    {TECLA_WIRE_V3_SLOT_DHT22_1, "dht22-1"},
    {TECLA_WIRE_V3_SLOT_VEML7700_1, "veml7700-1"},
    {TECLA_WIRE_V3_SLOT_SEN0193_A0, "sen0193-1"},
    {TECLA_WIRE_V3_SLOT_SEN0193_A1, "sen0193-2"},
    {TECLA_WIRE_V3_SLOT_SEN0193_A2, "sen0193-3"},
    {TECLA_WIRE_V3_SLOT_SEN0193_A3, "sen0193-4"},
};

static bool hash_nonzero(const uint8_t *hash)
{
    uint8_t combined = 0U;
    for (size_t i = 0U; i < 32U; ++i) combined |= hash[i];
    return combined != 0U;
}

static bool bytes_nonzero(const uint8_t *bytes, size_t length)
{
    uint8_t combined = 0U;
    for (size_t i = 0U; i < length; ++i) combined |= bytes[i];
    return combined != 0U;
}

static bool uuid_v4_shape(const uint8_t bytes[16])
{
    const uint8_t version = (uint8_t)((bytes[6] >> 4) & 0x0FU);
    return version >= 1U && version <= 8U && (bytes[8] & 0xC0U) == 0x80U;
}

static bool state_is_operational(uint8_t state)
{
    return state == TECLA_GATEWAY_ADMIN_OPERATIONAL;
}

static const tecla_gateway_telemetry_node_map_t *find_node(
    const tecla_gateway_telemetry_manifest_t *manifest, uint32_t firmware_node_id)
{
    const tecla_gateway_telemetry_node_map_t *found = NULL;
    for (uint8_t i = 0U; i < manifest->node_count; ++i) {
        const tecla_gateway_telemetry_node_map_t *node = &manifest->nodes[i];
        if (node->firmware_node_id != firmware_node_id) continue;
        if (found != NULL) return NULL;
        found = node;
    }
    return found;
}

uint8_t tecla_gateway_telemetry_measurement_code_from_catalog(
    const char *name, const char *unit)
{
    if (name == NULL || unit == NULL) return 0U;
    for (size_t i = 0U; i < sizeof(measurements) / sizeof(measurements[0]); ++i) {
        if (strcmp(name, measurements[i].name) == 0 &&
            strcmp(unit, measurements[i].unit) == 0)
            return measurements[i].code;
    }
    return 0U;
}

const char *tecla_gateway_telemetry_measurement_unit(uint8_t measurement_code)
{
    for (size_t i = 0U; i < sizeof(measurements) / sizeof(measurements[0]); ++i)
        if (measurements[i].code == measurement_code) return measurements[i].unit;
    return NULL;
}

uint8_t tecla_gateway_telemetry_slot_code_for_identity(
    const char *sensor_firmware_id)
{
    if (sensor_firmware_id == NULL) return 0U;
    // Sin distinguir mayúsculas/minúsculas (los IDs del registro van en minúsculas).
    for (size_t i = 0U; i < sizeof(sensor_slots) / sizeof(sensor_slots[0]); ++i) {
        const char *a = sensor_firmware_id;
        const char *b = sensor_slots[i].sensor_firmware_id;
        while (*a != '\0' && *b != '\0' &&
               (char)((*a >= 'A' && *a <= 'Z') ? *a - 'A' + 'a' : *a) == *b) {
            ++a;
            ++b;
        }
        if (*a == '\0' && *b == '\0') return sensor_slots[i].slot_code;
    }
    return 0U;
}

bool tecla_gateway_telemetry_slot_identity(uint8_t slot_code,
    char *sensor_firmware_id, size_t sensor_capacity)
{
    if (sensor_firmware_id == NULL || sensor_capacity == 0U) return false;
    for (size_t i = 0U; i < sizeof(sensor_slots) / sizeof(sensor_slots[0]); ++i) {
        const sensor_slot_definition_t *slot = &sensor_slots[i];
        if (slot->slot_code != slot_code) continue;
        const size_t sensor_length = strlen(slot->sensor_firmware_id);
        if (sensor_length >= sensor_capacity) return false;
        memcpy(sensor_firmware_id, slot->sensor_firmware_id, sensor_length + 1U);
        return true;
    }
    return false;
}

bool tecla_gateway_telemetry_manifest_refresh_same_revision(
    tecla_gateway_telemetry_manifest_t *cached,
    const tecla_gateway_telemetry_manifest_t *fresh,
    bool *changed)
{
    if (changed != NULL) *changed = false;
    if (cached == NULL || fresh == NULL || changed == NULL ||
        !cached->valid || !fresh->valid ||
        cached->node_count != fresh->node_count ||
        cached->node_count > TECLA_GATEWAY_TELEMETRY_MAX_NODES ||
        memcmp(cached->manifest_revision, fresh->manifest_revision, 32U) != 0 ||
        memcmp(cached->assignment_revision, fresh->assignment_revision, 32U) != 0)
        return false;
    *changed = memcmp(cached, fresh, sizeof(*fresh)) != 0;
    if (*changed) *cached = *fresh;
    return true;
}

tecla_gateway_telemetry_map_status_t tecla_gateway_telemetry_map_frame(
    const tecla_gateway_telemetry_manifest_t *manifest,
    const tecla_wire_v3_header_t *header,
    const tecla_wire_v3_telemetry_t *telemetry,
    tecla_gateway_telemetry_api_batch_t *batch)
{
    if (manifest == NULL || header == NULL || telemetry == NULL || batch == NULL ||
        !manifest->valid || manifest->node_count > TECLA_GATEWAY_TELEMETRY_MAX_NODES ||
        telemetry->reading_count > TECLA_GATEWAY_TELEMETRY_MAX_READINGS)
        return TECLA_GATEWAY_TELEMETRY_MAP_INVALID_ARGUMENT;
    memset(batch, 0, sizeof(*batch));
    if (header->firmware_node_id == 0U || header->seq == 0U ||
        header->seq == UINT32_MAX || !bytes_nonzero(header->boot_id, sizeof(header->boot_id)) ||
        !uuid_v4_shape(header->boot_id))
        return TECLA_GATEWAY_TELEMETRY_MAP_INVALID_IDENTITY;
    if (telemetry->effective_mode != 1U)
        return TECLA_GATEWAY_TELEMETRY_MAP_LOCAL_ONLY;
    if (!hash_nonzero(manifest->manifest_revision) ||
        !hash_nonzero(manifest->assignment_revision) ||
        memcmp(telemetry->manifest_revision, manifest->manifest_revision, 32U) != 0 ||
        memcmp(telemetry->assignment_revision, manifest->assignment_revision, 32U) != 0)
        return TECLA_GATEWAY_TELEMETRY_MAP_STALE_MANIFEST;

    const tecla_gateway_telemetry_node_map_t *node =
        find_node(manifest, header->firmware_node_id);
    if (node == NULL) return TECLA_GATEWAY_TELEMETRY_MAP_NODE_NOT_FOUND;
    if (node->sensor_count > TECLA_GATEWAY_TELEMETRY_MAX_SENSORS)
        return TECLA_GATEWAY_TELEMETRY_MAP_INVALID_ARGUMENT;
    if (node->dispositivo_id == 0U || node->firmware_node_id != header->firmware_node_id)
        return TECLA_GATEWAY_TELEMETRY_MAP_INVALID_IDENTITY;
    if (!state_is_operational(node->administrative_state))
        return TECLA_GATEWAY_TELEMETRY_MAP_NODE_NOT_OPERATIONAL;

    batch->dispositivo_id = node->dispositivo_id;
    batch->firmware_node_id = header->firmware_node_id;
    batch->seq = header->seq;
    batch->sample_uptime_ms = telemetry->sample_uptime_ms;
    batch->sample_interval_seconds = telemetry->sample_interval_s;
    memcpy(batch->boot_id, header->boot_id, sizeof(batch->boot_id));
    memcpy(batch->manifest_revision, manifest->manifest_revision, 32U);
    memcpy(batch->assignment_revision, manifest->assignment_revision, 32U);
    batch->battery_percent = telemetry->battery_percent;

    for (uint8_t i = 0U; i < telemetry->reading_count; ++i) {
        const tecla_wire_v3_reading_t *reading = &telemetry->readings[i];
        if (!isfinite(reading->value)) return TECLA_GATEWAY_TELEMETRY_MAP_INVALID_VALUE;
        const tecla_gateway_telemetry_sensor_map_t *sensor = NULL;
        for (uint8_t sensor_index = 0U; sensor_index < node->sensor_count; ++sensor_index) {
            const tecla_gateway_telemetry_sensor_map_t *candidate = &node->sensors[sensor_index];
            if (candidate->slot_code != 0U && candidate->slot_code == reading->slot_code) {
                if (sensor != NULL) return TECLA_GATEWAY_TELEMETRY_MAP_UNKNOWN_SLOT;
                sensor = candidate;
            }
        }
        if (sensor == NULL || sensor->sensor_id == 0U)
            return TECLA_GATEWAY_TELEMETRY_MAP_UNKNOWN_SLOT;
        if (reading->measurement_code ==
                TECLA_WIRE_V3_MEASUREMENT_DIAGNOSTIC_MILLIVOLTS) {
            if (reading->slot_code < TECLA_WIRE_V3_SLOT_SEN0193_A0 ||
                reading->slot_code > TECLA_WIRE_V3_SLOT_SEN0193_A3)
                return TECLA_GATEWAY_TELEMETRY_MAP_UNKNOWN_MEASUREMENT;
            batch->skipped_local_count++;
            continue;
        }
        if (reading->measurement_code == 0U ||
            reading->measurement_code > TECLA_GATEWAY_TELEMETRY_MAX_MEASUREMENTS ||
            sensor->tipo_dato_ids[reading->measurement_code] == 0U)
            return TECLA_GATEWAY_TELEMETRY_MAP_UNKNOWN_MEASUREMENT;

        // Las lecturas inválidas y sensores con restricción administrativa se
        // conservan localmente; no se presentan como mediciones productivas.
        if (reading->sensor_health != 1U ||
            !state_is_operational(sensor->administrative_state)) {
            batch->skipped_local_count++;
            continue;
        }
        const char *unit = tecla_gateway_telemetry_measurement_unit(reading->measurement_code);
        if (unit == NULL) return TECLA_GATEWAY_TELEMETRY_MAP_UNKNOWN_MEASUREMENT;
        for (uint8_t prior = 0U; prior < batch->reading_count; ++prior) {
            if (batch->readings[prior].sensor_id == sensor->sensor_id &&
                batch->readings[prior].tipo_dato_id == sensor->tipo_dato_ids[reading->measurement_code])
                return TECLA_GATEWAY_TELEMETRY_MAP_DUPLICATE_READING;
        }
        if (batch->reading_count >= TECLA_GATEWAY_TELEMETRY_MAX_READINGS)
            return TECLA_GATEWAY_TELEMETRY_MAP_INVALID_ARGUMENT;
        tecla_gateway_telemetry_api_reading_t *mapped =
            &batch->readings[batch->reading_count];
        mapped->sensor_id = sensor->sensor_id;
        mapped->tipo_dato_id = sensor->tipo_dato_ids[reading->measurement_code];
        mapped->slot_code = reading->slot_code;
        mapped->measurement_code = reading->measurement_code;
        mapped->dato = reading->value;
        if (!tecla_gateway_telemetry_slot_identity(reading->slot_code,
                mapped->sensor_firmware_id, sizeof(mapped->sensor_firmware_id)) ||
            strlen(unit) >= sizeof(mapped->unidad))
            return TECLA_GATEWAY_TELEMETRY_MAP_UNKNOWN_SLOT;
        memcpy(mapped->unidad, unit, strlen(unit) + 1U);
        batch->reading_count++;
    }
    return batch->reading_count == 0U
        ? TECLA_GATEWAY_TELEMETRY_MAP_LOCAL_ONLY
        : TECLA_GATEWAY_TELEMETRY_MAP_OK;
}

bool tecla_gateway_telemetry_outcomes_complete(
    const tecla_gateway_telemetry_api_batch_t *batch,
    const tecla_gateway_telemetry_item_outcome_t *outcomes,
    size_t outcome_count)
{
    if (batch == NULL || outcomes == NULL || batch->reading_count == 0U ||
        outcome_count != batch->reading_count) return false;
    bool matched[TECLA_GATEWAY_TELEMETRY_MAX_READINGS] = {false};
    for (size_t i = 0U; i < outcome_count; ++i) {
        if (outcomes[i].status < TECLA_GATEWAY_ITEM_ACCEPTED ||
            outcomes[i].status > TECLA_GATEWAY_ITEM_REJECTED) return false;
        size_t match = batch->reading_count;
        for (size_t j = 0U; j < batch->reading_count; ++j) {
            if (batch->readings[j].sensor_id == outcomes[i].sensor_id &&
                batch->readings[j].tipo_dato_id == outcomes[i].tipo_dato_id) {
                match = j;
                break;
            }
        }
        if (match == batch->reading_count || matched[match]) return false;
        matched[match] = true;
    }
    for (uint8_t i = 0U; i < batch->reading_count; ++i)
        if (!matched[i]) return false;
    return true;
}

static bool json_append(char *output, size_t capacity, size_t *used,
                        const char *format, ...)
{
    if (output == NULL || used == NULL || *used >= capacity) return false;
    va_list args;
    va_start(args, format);
    const int written = vsnprintf(output + *used, capacity - *used, format, args);
    va_end(args);
    if (written < 0 || (size_t)written >= capacity - *used) return false;
    *used += (size_t)written;
    return true;
}

static void json_hex(const uint8_t *bytes, size_t byte_count, char *out)
{
    static const char digits[] = "0123456789abcdef";
    for (size_t i = 0U; i < byte_count; ++i) {
        out[i * 2U] = digits[(bytes[i] >> 4) & 0x0FU];
        out[(i * 2U) + 1U] = digits[bytes[i] & 0x0FU];
    }
    out[byte_count * 2U] = '\0';
}

static void json_uuid(const uint8_t bytes[16], char out[37])
{
    static const char digits[] = "0123456789abcdef";
    size_t output = 0U;
    for (size_t i = 0U; i < 16U; ++i) {
        if (i == 4U || i == 6U || i == 8U || i == 10U) out[output++] = '-';
        out[output++] = digits[(bytes[i] >> 4) & 0x0FU];
        out[output++] = digits[bytes[i] & 0x0FU];
    }
    out[output] = '\0';
}

bool tecla_gateway_telemetry_build_json(
    const tecla_gateway_telemetry_api_batch_t *batch,
    char *output, size_t output_capacity, size_t *output_length)
{
    if (batch == NULL || output == NULL || output_capacity == 0U ||
        output_length == NULL || batch->dispositivo_id == 0U ||
        batch->firmware_node_id == 0U || batch->seq == 0U ||
        batch->seq == UINT32_MAX || batch->reading_count == 0U ||
        batch->reading_count > TECLA_GATEWAY_TELEMETRY_MAX_READINGS ||
        !bytes_nonzero(batch->boot_id, sizeof(batch->boot_id)) ||
        !uuid_v4_shape(batch->boot_id) ||
        !hash_nonzero(batch->manifest_revision) ||
        !hash_nonzero(batch->assignment_revision)) return false;
    char boot_id[37];
    char manifest_revision[65];
    char assignment_revision[65];
    json_uuid(batch->boot_id, boot_id);
    json_hex(batch->manifest_revision, 32U, manifest_revision);
    json_hex(batch->assignment_revision, 32U, assignment_revision);
    output[0] = '\0';
    size_t used = 0U;
    if (!json_append(output, output_capacity, &used,
            "{\"dispositivo_id\":%lu,\"firmware_node_id\":%lu,\"boot_id\":\"%s\",\"seq\":%lu,\"sample_uptime_ms\":%llu,\"time_quality\":\"UNSYNCED\",\"manifest_revision\":\"%s\",\"assignment_revision\":\"%s\"",
            (unsigned long)batch->dispositivo_id,
            (unsigned long)batch->firmware_node_id, boot_id,
            (unsigned long)batch->seq,
            (unsigned long long)batch->sample_uptime_ms,
            manifest_revision, assignment_revision)) return false;
    // La API acepta intervalos configurados entre 5 y 86400 s. Un valor
    // inválido no se añade al POST para no provocar su rechazo permanente.
    if (batch->sample_interval_seconds >= 5U &&
        batch->sample_interval_seconds <= 86400U &&
        !json_append(output, output_capacity, &used,
            ",\"intervalo_lectura_segundos\":%lu",
            (unsigned long)batch->sample_interval_seconds)) return false;
    if (batch->battery_percent <= 100U &&
        !json_append(output, output_capacity, &used,
            ",\"bateria_porcentaje\":%u", (unsigned)batch->battery_percent)) return false;
    if (!json_append(output, output_capacity, &used, ",\"lecturas\":[")) return false;
    for (uint8_t i = 0U; i < batch->reading_count; ++i) {
        const tecla_gateway_telemetry_api_reading_t *reading = &batch->readings[i];
        char expected_sensor[32];
        const char *unit = tecla_gateway_telemetry_measurement_unit(
            reading->measurement_code);
        if (reading->sensor_id == 0U || reading->tipo_dato_id == 0U ||
            !isfinite(reading->dato) || unit == NULL ||
            strcmp(unit, reading->unidad) != 0 ||
            !tecla_gateway_telemetry_slot_identity(reading->slot_code,
                expected_sensor, sizeof(expected_sensor)) ||
            strcmp(expected_sensor, reading->sensor_firmware_id) != 0) return false;
        if (!json_append(output, output_capacity, &used,
                "%s{\"sensor_id\":%lu,\"sensor_firmware_id\":\"%s\",\"tipo_dato_id\":%lu,\"dato\":%.9g,\"unidad\":\"%s\"}",
                i == 0U ? "" : ",",
                (unsigned long)reading->sensor_id,
                expected_sensor,
                (unsigned long)reading->tipo_dato_id,
                (double)reading->dato, unit)) return false;
    }
    if (!json_append(output, output_capacity, &used, "]}")) return false;
    *output_length = used;
    return true;
}

const char *tecla_gateway_telemetry_map_status_name(
    tecla_gateway_telemetry_map_status_t status)
{
    switch (status) {
    case TECLA_GATEWAY_TELEMETRY_MAP_OK: return "mapped";
    case TECLA_GATEWAY_TELEMETRY_MAP_LOCAL_ONLY: return "local_only";
    case TECLA_GATEWAY_TELEMETRY_MAP_INVALID_ARGUMENT: return "invalid_argument";
    case TECLA_GATEWAY_TELEMETRY_MAP_INVALID_IDENTITY: return "invalid_identity";
    case TECLA_GATEWAY_TELEMETRY_MAP_NODE_NOT_FOUND: return "node_not_found";
    case TECLA_GATEWAY_TELEMETRY_MAP_STALE_MANIFEST: return "stale_manifest";
    case TECLA_GATEWAY_TELEMETRY_MAP_NODE_NOT_OPERATIONAL: return "node_not_operational";
    case TECLA_GATEWAY_TELEMETRY_MAP_UNKNOWN_SLOT: return "unknown_slot";
    case TECLA_GATEWAY_TELEMETRY_MAP_UNKNOWN_MEASUREMENT: return "unknown_measurement";
    case TECLA_GATEWAY_TELEMETRY_MAP_DUPLICATE_READING: return "duplicate_reading";
    case TECLA_GATEWAY_TELEMETRY_MAP_INVALID_VALUE: return "invalid_value";
    default: return "unknown";
    }
}
