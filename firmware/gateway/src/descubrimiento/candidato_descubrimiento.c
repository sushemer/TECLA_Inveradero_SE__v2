#include "candidato_descubrimiento.h"

#include <stdbool.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static bool mac_is_unicast(const uint8_t mac[6])
{
    uint8_t aggregate = 0U;
    for (size_t i = 0U; i < 6U; ++i) aggregate |= mac[i];
    return aggregate != 0U && (mac[0] & 1U) == 0U;
}

static bool boot_id_is_rfc4122(const uint8_t boot_id[16])
{
    uint8_t aggregate = 0U;
    for (size_t i = 0U; i < 16U; ++i) aggregate |= boot_id[i];
    const uint8_t version = (uint8_t)(boot_id[6] >> 4U);
    return aggregate != 0U && version >= 1U && version <= 5U &&
           (boot_id[8] & 0xC0U) == 0x80U;
}

static bool candidate_valid(const tecla_gateway_discovery_candidate_t *candidate)
{
    if (candidate == NULL || candidate->firmware_node_id == 0U ||
        !mac_is_unicast(candidate->mac) || !boot_id_is_rfc4122(candidate->boot_id) ||
        candidate->capabilities.slot_count > TECLA_WIRE_V3_MAX_SLOTS) return false;

    for (uint8_t i = 0U; i < candidate->capabilities.slot_count; ++i) {
        const tecla_wire_v3_capability_t *slot = &candidate->capabilities.slots[i];
        if (slot->slot_code == 0U || slot->measurement_count == 0U ||
            slot->measurement_count > TECLA_WIRE_V3_MAX_MEASUREMENTS) return false;
        for (uint8_t j = 0U; j < i; ++j) {
            if (candidate->capabilities.slots[j].slot_code == slot->slot_code) return false;
        }
        for (uint8_t j = 0U; j < slot->measurement_count; ++j) {
            if (slot->measurement_codes[j] == 0U) return false;
            for (uint8_t k = 0U; k < j; ++k) {
                if (slot->measurement_codes[k] == slot->measurement_codes[j]) return false;
            }
        }
    }
    return true;
}

static bool append_format(char *output, size_t capacity, size_t *used,
                          const char *format, ...)
{
    if (output == NULL || used == NULL || *used >= capacity) return false;
    va_list args;
    va_start(args, format);
    const int written = vsnprintf(output + *used, capacity - *used, format, args);
    va_end(args);
    if (written < 0 || (size_t)written >= capacity - *used) {
        output[0] = '\0';
        *used = 0U;
        return false;
    }
    *used += (size_t)written;
    return true;
}

tecla_gateway_discovery_status_t tecla_gateway_discovery_candidate_json(
    const tecla_gateway_discovery_candidate_t *candidate,
    char *output, size_t output_capacity, size_t *output_length)
{
    if (output_length != NULL) *output_length = 0U;
    if (output == NULL || output_capacity == 0U || output_length == NULL)
        return TECLA_GATEWAY_DISCOVERY_INVALID_ARGUMENT;
    output[0] = '\0';
    if (!candidate_valid(candidate)) return TECLA_GATEWAY_DISCOVERY_INVALID_CANDIDATE;

    char boot_id[37];
    (void)snprintf(boot_id, sizeof(boot_id),
        "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x",
        (unsigned)candidate->boot_id[0], (unsigned)candidate->boot_id[1],
        (unsigned)candidate->boot_id[2], (unsigned)candidate->boot_id[3],
        (unsigned)candidate->boot_id[4], (unsigned)candidate->boot_id[5],
        (unsigned)candidate->boot_id[6], (unsigned)candidate->boot_id[7],
        (unsigned)candidate->boot_id[8], (unsigned)candidate->boot_id[9],
        (unsigned)candidate->boot_id[10], (unsigned)candidate->boot_id[11],
        (unsigned)candidate->boot_id[12], (unsigned)candidate->boot_id[13],
        (unsigned)candidate->boot_id[14], (unsigned)candidate->boot_id[15]);

    size_t used = 0U;
    if (!append_format(output, output_capacity, &used,
        "{\"nodes\":[{\"firmware_node_id\":%lu,\"mac_address\":\"%02X:%02X:%02X:%02X:%02X:%02X\",\"boot_id\":\"%s\",\"wire_version\":\"v3\",\"firmware_version\":null,\"capabilities\":[",
        (unsigned long)candidate->firmware_node_id,
        (unsigned)candidate->mac[0], (unsigned)candidate->mac[1],
        (unsigned)candidate->mac[2], (unsigned)candidate->mac[3],
        (unsigned)candidate->mac[4], (unsigned)candidate->mac[5], boot_id))
        return TECLA_GATEWAY_DISCOVERY_BUFFER_TOO_SMALL;

    for (uint8_t i = 0U; i < candidate->capabilities.slot_count; ++i) {
        const tecla_wire_v3_capability_t *slot = &candidate->capabilities.slots[i];
        if (!append_format(output, output_capacity, &used,
            "%s{\"slot_code\":%u,\"measurement_codes\":[",
            i == 0U ? "" : ",", (unsigned)slot->slot_code))
            return TECLA_GATEWAY_DISCOVERY_BUFFER_TOO_SMALL;
        for (uint8_t j = 0U; j < slot->measurement_count; ++j) {
            if (!append_format(output, output_capacity, &used, "%s%u",
                j == 0U ? "" : ",", (unsigned)slot->measurement_codes[j]))
                return TECLA_GATEWAY_DISCOVERY_BUFFER_TOO_SMALL;
        }
        if (!append_format(output, output_capacity, &used, "]}"))
            return TECLA_GATEWAY_DISCOVERY_BUFFER_TOO_SMALL;
    }
    if (!append_format(output, output_capacity, &used, "]}]}"))
        return TECLA_GATEWAY_DISCOVERY_BUFFER_TOO_SMALL;
    *output_length = used;
    return TECLA_GATEWAY_DISCOVERY_OK;
}
