#include "constructor_configuracion_manifiesto.h"

#include <string.h>

static bool valid_sample_interval(uint32_t seconds){
    return seconds >= 30U && seconds <= 65535U;
}

static bool hash_is_nonzero(const uint8_t hash[32])
{
    uint8_t combined = 0U;
    for (size_t i = 0U; i < 32U; ++i) combined |= hash[i];
    return combined != 0U;
}

static uint8_t node_mode(uint8_t administrative_state)
{
    switch (administrative_state) {
    case TECLA_GATEWAY_ADMIN_OPERATIONAL: return 1U;
    // FALLANDO describe la comunicación; el nodo debe poder despertar,
    // reportar y recuperarse. Solo INACTIVO/RETIRADO detiene su actividad.
    case TECLA_GATEWAY_ADMIN_FAULT: return 1U;
    case TECLA_GATEWAY_ADMIN_MAINTENANCE: return 3U;
    case TECLA_GATEWAY_ADMIN_INACTIVE:
    case TECLA_GATEWAY_ADMIN_RETIRED: return 2U;
    default: return 0U;
    }
}

static uint8_t sensor_mode(uint8_t administrative_state)
{
    switch (administrative_state) {
    case TECLA_GATEWAY_ADMIN_OPERATIONAL: return 1U;
    case TECLA_GATEWAY_ADMIN_MAINTENANCE: return 3U;
    case TECLA_GATEWAY_ADMIN_INACTIVE:
    case TECLA_GATEWAY_ADMIN_RETIRED:
    case TECLA_GATEWAY_ADMIN_FAULT: return 2U;
    default: return 0U;
    }
}

tecla_gateway_manifest_config_status_t tecla_gateway_manifest_config_build(
    const tecla_gateway_manifest_node_view_t *node,
    const uint8_t manifest_revision[32], const uint8_t assignment_revision[32],
    tecla_wire_v3_manifest_config_t *configuration_out)
{
    if (node == NULL || manifest_revision == NULL || assignment_revision == NULL ||
        configuration_out == NULL || node->slot_count > TECLA_WIRE_V3_MAX_SLOTS)
        return TECLA_GATEWAY_MANIFEST_CONFIG_INVALID_ARGUMENT;
    if (!hash_is_nonzero(manifest_revision) || !hash_is_nonzero(assignment_revision))
        return TECLA_GATEWAY_MANIFEST_CONFIG_INVALID_HASH;
    if (!valid_sample_interval(node->sample_interval_seconds) ||
        node->management_poll_interval_seconds < 60U ||
        node->management_poll_interval_seconds > 86400U)
        return TECLA_GATEWAY_MANIFEST_CONFIG_INVALID_INTERVAL;
    const uint8_t mode = node_mode(node->administrative_state);
    if (mode == 0U) return TECLA_GATEWAY_MANIFEST_CONFIG_UNKNOWN_STATE;

    tecla_wire_v3_manifest_config_t next = {0};
    next.effective_mode = mode;
    next.sample_interval_s = (uint16_t)node->sample_interval_seconds;
    next.management_poll_interval_s = node->management_poll_interval_seconds;
    memcpy(next.manifest_revision, manifest_revision, 32U);
    memcpy(next.assignment_revision, assignment_revision, 32U);
    for (uint8_t i = 0U; i < node->slot_count; ++i) {
        const tecla_gateway_manifest_slot_view_t *source = &node->slots[i];
        if (source->slot_code == 0U) continue; // Sensor desconocido o no compilado.
        const bool supported_slot = source->slot_code == TECLA_WIRE_V3_SLOT_DHT22_1 ||
            source->slot_code == TECLA_WIRE_V3_SLOT_VEML7700_1 ||
            (source->slot_code >= TECLA_WIRE_V3_SLOT_SEN0193_A0 &&
             source->slot_code <= TECLA_WIRE_V3_SLOT_SEN0193_A3);
        if (!supported_slot)
            return TECLA_GATEWAY_MANIFEST_CONFIG_UNSUPPORTED_SLOT;
        for (uint8_t j = 0U; j < i; ++j)
            if (node->slots[j].slot_code == source->slot_code)
                return TECLA_GATEWAY_MANIFEST_CONFIG_DUPLICATE_SLOT;
        const uint8_t sensor_admin = sensor_mode(source->administrative_state);
        if (sensor_admin == 0U) return TECLA_GATEWAY_MANIFEST_CONFIG_UNKNOWN_STATE;
        tecla_wire_v3_slot_t *target = &next.slots[next.slot_count++];
        target->slot_code = source->slot_code;
        target->estado_administrativo = sensor_admin;
        // En mantenimiento se permiten diagnósticos locales de sensores
        // activos o en mantenimiento. Los inactivos/retirados siguen excluidos;
        // el gateway filtra lo que puede enviarse al servidor.
        target->enabled = ((mode == 1U || mode == 3U) &&
            (sensor_admin == 1U || sensor_admin == 3U)) ? 1U : 0U;
    }
    *configuration_out = next;
    return TECLA_GATEWAY_MANIFEST_CONFIG_OK;
}

bool tecla_gateway_manifest_config_has_enabled_slots(
    const tecla_wire_v3_manifest_config_t *configuration)
{
    if (configuration == NULL || configuration->slot_count > TECLA_WIRE_V3_MAX_SLOTS)
        return false;
    for (uint8_t i = 0U; i < configuration->slot_count; ++i)
        if (configuration->slots[i].enabled != 0U) return true;
    return false;
}
