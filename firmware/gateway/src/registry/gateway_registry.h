#ifndef TECLA_GATEWAY_REGISTRY_H
#define TECLA_GATEWAY_REGISTRY_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "gateway_dispatch.h"

#define TECLA_GATEWAY_REGISTRY_MAX_NODES TECLA_WIRE_V3_MAX_BINDINGS
#define TECLA_GATEWAY_REGISTRY_SNAPSHOT_SIZE 176U

typedef struct {
    uint8_t node_count;
    uint8_t manifest_revision[32];
    uint8_t assignment_revision[32];
    tecla_wire_v3_binding_t nodes[TECLA_GATEWAY_REGISTRY_MAX_NODES];
} tecla_gateway_registry_snapshot_t;

typedef enum {
    TECLA_GATEWAY_REGISTRY_OK = 0,
    TECLA_GATEWAY_REGISTRY_INVALID_ARGUMENT,
    TECLA_GATEWAY_REGISTRY_INVALID_SNAPSHOT,
    TECLA_GATEWAY_REGISTRY_BAD_FORMAT,
    TECLA_GATEWAY_REGISTRY_BAD_CHECKSUM,
    TECLA_GATEWAY_REGISTRY_BAD_VERSION,
    TECLA_GATEWAY_REGISTRY_CAPACITY
} tecla_gateway_registry_status_t;

tecla_gateway_registry_status_t tecla_gateway_registry_validate(
    const tecla_gateway_registry_snapshot_t *snapshot);
tecla_gateway_registry_status_t tecla_gateway_registry_encode(
    const tecla_gateway_registry_snapshot_t *snapshot,
    uint8_t out[TECLA_GATEWAY_REGISTRY_SNAPSHOT_SIZE]);
tecla_gateway_registry_status_t tecla_gateway_registry_decode(
    const uint8_t *data, size_t len,
    tecla_gateway_registry_snapshot_t *snapshot_out);
bool tecla_gateway_registry_equal(const tecla_gateway_registry_snapshot_t *a,
                                  const tecla_gateway_registry_snapshot_t *b);
bool tecla_gateway_registry_parse_mac(const char *text, uint8_t mac_out[6]);

#endif
