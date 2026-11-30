#include "gateway_registry.h"

#include <string.h>

#define SNAPSHOT_HEADER_SIZE 72U
#define SNAPSHOT_ENTRY_SIZE 10U
#define SNAPSHOT_CRC_OFFSET (TECLA_GATEWAY_REGISTRY_SNAPSHOT_SIZE - 4U)

static uint32_t crc32_ieee(const uint8_t *data, size_t len)
{
    uint32_t crc = UINT32_C(0xffffffff);
    for (size_t i = 0U; i < len; ++i) {
        crc ^= data[i];
        for (uint8_t bit = 0U; bit < 8U; ++bit) {
            const uint32_t mask = (uint32_t)-(int32_t)(crc & 1U);
            crc = (crc >> 1) ^ (UINT32_C(0xedb88320) & mask);
        }
    }
    return ~crc;
}

static uint32_t read_le32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void write_le32(uint8_t *p, uint32_t value)
{
    p[0] = (uint8_t)value;
    p[1] = (uint8_t)(value >> 8);
    p[2] = (uint8_t)(value >> 16);
    p[3] = (uint8_t)(value >> 24);
}

tecla_gateway_registry_status_t tecla_gateway_registry_validate(
    const tecla_gateway_registry_snapshot_t *snapshot)
{
    if (snapshot == NULL) return TECLA_GATEWAY_REGISTRY_INVALID_ARGUMENT;
    if (snapshot->node_count > TECLA_GATEWAY_REGISTRY_MAX_NODES)
        return TECLA_GATEWAY_REGISTRY_CAPACITY;
    for (uint8_t i = 0U; i < snapshot->node_count; ++i) {
        const tecla_wire_v3_binding_t *node = &snapshot->nodes[i];
        uint8_t aggregate = 0U;
        for (size_t b = 0U; b < sizeof(node->mac); ++b) aggregate |= node->mac[b];
        if (node->firmware_node_id == 0U || aggregate == 0U || (node->mac[0] & 1U) != 0U)
            return TECLA_GATEWAY_REGISTRY_INVALID_SNAPSHOT;
        for (uint8_t j = 0U; j < i; ++j) {
            if (snapshot->nodes[j].firmware_node_id == node->firmware_node_id ||
                memcmp(snapshot->nodes[j].mac, node->mac, sizeof(node->mac)) == 0)
                return TECLA_GATEWAY_REGISTRY_INVALID_SNAPSHOT;
        }
    }
    return TECLA_GATEWAY_REGISTRY_OK;
}

tecla_gateway_registry_status_t tecla_gateway_registry_encode(
    const tecla_gateway_registry_snapshot_t *snapshot,
    uint8_t out[TECLA_GATEWAY_REGISTRY_SNAPSHOT_SIZE])
{
    if (snapshot == NULL || out == NULL) return TECLA_GATEWAY_REGISTRY_INVALID_ARGUMENT;
    const tecla_gateway_registry_status_t valid = tecla_gateway_registry_validate(snapshot);
    if (valid != TECLA_GATEWAY_REGISTRY_OK) return valid;
    memset(out, 0, TECLA_GATEWAY_REGISTRY_SNAPSHOT_SIZE);
    memcpy(out, "TGR1", 4U);
    out[4] = 1U;
    out[5] = snapshot->node_count;
    memcpy(out + 8U, snapshot->manifest_revision, sizeof(snapshot->manifest_revision));
    memcpy(out + 40U, snapshot->assignment_revision, sizeof(snapshot->assignment_revision));
    for (uint8_t i = 0U; i < snapshot->node_count; ++i) {
        uint8_t *entry = out + SNAPSHOT_HEADER_SIZE + ((size_t)i * SNAPSHOT_ENTRY_SIZE);
        write_le32(entry, snapshot->nodes[i].firmware_node_id);
        memcpy(entry + 4U, snapshot->nodes[i].mac, sizeof(snapshot->nodes[i].mac));
    }
    write_le32(out + SNAPSHOT_CRC_OFFSET, crc32_ieee(out, SNAPSHOT_CRC_OFFSET));
    return TECLA_GATEWAY_REGISTRY_OK;
}

tecla_gateway_registry_status_t tecla_gateway_registry_decode(
    const uint8_t *data, size_t len,
    tecla_gateway_registry_snapshot_t *snapshot_out)
{
    if (data == NULL || snapshot_out == NULL) return TECLA_GATEWAY_REGISTRY_INVALID_ARGUMENT;
    if (len != TECLA_GATEWAY_REGISTRY_SNAPSHOT_SIZE) return TECLA_GATEWAY_REGISTRY_BAD_FORMAT;
    if (memcmp(data, "TGR1", 4U) != 0) return TECLA_GATEWAY_REGISTRY_BAD_FORMAT;
    if (data[4] != 1U) return TECLA_GATEWAY_REGISTRY_BAD_VERSION;
    if (data[6] != 0U || data[7] != 0U || data[5] > TECLA_GATEWAY_REGISTRY_MAX_NODES)
        return data[5] > TECLA_GATEWAY_REGISTRY_MAX_NODES
            ? TECLA_GATEWAY_REGISTRY_CAPACITY : TECLA_GATEWAY_REGISTRY_BAD_FORMAT;
    if (read_le32(data + SNAPSHOT_CRC_OFFSET) != crc32_ieee(data, SNAPSHOT_CRC_OFFSET))
        return TECLA_GATEWAY_REGISTRY_BAD_CHECKSUM;
    tecla_gateway_registry_snapshot_t decoded = {0};
    decoded.node_count = data[5];
    memcpy(decoded.manifest_revision, data + 8U, sizeof(decoded.manifest_revision));
    memcpy(decoded.assignment_revision, data + 40U, sizeof(decoded.assignment_revision));
    for (uint8_t i = 0U; i < TECLA_GATEWAY_REGISTRY_MAX_NODES; ++i) {
        const uint8_t *entry = data + SNAPSHOT_HEADER_SIZE + ((size_t)i * SNAPSHOT_ENTRY_SIZE);
        if (i < decoded.node_count) {
            decoded.nodes[i].firmware_node_id = read_le32(entry);
            memcpy(decoded.nodes[i].mac, entry + 4U, sizeof(decoded.nodes[i].mac));
        } else {
            for (size_t b = 0U; b < SNAPSHOT_ENTRY_SIZE; ++b) {
                if (entry[b] != 0U) return TECLA_GATEWAY_REGISTRY_BAD_FORMAT;
            }
        }
    }
    const tecla_gateway_registry_status_t valid = tecla_gateway_registry_validate(&decoded);
    if (valid != TECLA_GATEWAY_REGISTRY_OK) return valid;
    *snapshot_out = decoded;
    return TECLA_GATEWAY_REGISTRY_OK;
}

bool tecla_gateway_registry_equal(const tecla_gateway_registry_snapshot_t *a,
                                  const tecla_gateway_registry_snapshot_t *b)
{
    if (a == NULL || b == NULL || a->node_count != b->node_count ||
        memcmp(a->manifest_revision, b->manifest_revision, 32U) != 0 ||
        memcmp(a->assignment_revision, b->assignment_revision, 32U) != 0) return false;
    for (uint8_t i = 0U; i < a->node_count; ++i) {
        if (a->nodes[i].firmware_node_id != b->nodes[i].firmware_node_id ||
            memcmp(a->nodes[i].mac, b->nodes[i].mac, 6U) != 0) return false;
    }
    return true;
}

bool tecla_gateway_registry_parse_mac(const char *text, uint8_t mac_out[6])
{
    if (text == NULL || mac_out == NULL || strlen(text) != 17U) return false;
    uint8_t parsed[6];
    for (size_t i = 0U; i < 6U; ++i) {
        const size_t p = i * 3U;
        unsigned high = 0U;
        unsigned low = 0U;
        const char a = text[p];
        const char b = text[p + 1U];
        if (i != 0U && text[p - 1U] != ':') return false;
        if (text[p + 2U] != ':' && i != 5U) return false;
        if (a >= '0' && a <= '9') high = (unsigned)(a - '0');
        else if (a >= 'A' && a <= 'F') high = (unsigned)(a - 'A' + 10);
        else if (a >= 'a' && a <= 'f') high = (unsigned)(a - 'a' + 10);
        else return false;
        if (b >= '0' && b <= '9') low = (unsigned)(b - '0');
        else if (b >= 'A' && b <= 'F') low = (unsigned)(b - 'A' + 10);
        else if (b >= 'a' && b <= 'f') low = (unsigned)(b - 'a' + 10);
        else return false;
        parsed[i] = (uint8_t)((high << 4) | low);
    }
    uint8_t aggregate = 0U;
    for (size_t i = 0U; i < sizeof(parsed); ++i) aggregate |= parsed[i];
    if (aggregate == 0U || (parsed[0] & 1U) != 0U) return false;
    memcpy(mac_out, parsed, sizeof(parsed));
    return true;
}
