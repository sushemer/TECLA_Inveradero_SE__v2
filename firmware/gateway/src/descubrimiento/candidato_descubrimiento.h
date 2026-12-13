#ifndef TECLA_GATEWAY_DISCOVERY_CANDIDATE_H
#define TECLA_GATEWAY_DISCOVERY_CANDIDATE_H

#include <stddef.h>
#include <stdint.h>

#include "tecla_wire_v3.h"

#define TECLA_GATEWAY_DISCOVERY_JSON_CAPACITY 2048U

typedef struct {
    uint32_t firmware_node_id;
    uint8_t mac[6];
    uint8_t boot_id[16];
    tecla_wire_v3_capabilities_t capabilities;
} tecla_gateway_discovery_candidate_t;

typedef enum {
    TECLA_GATEWAY_DISCOVERY_OK = 0,
    TECLA_GATEWAY_DISCOVERY_INVALID_ARGUMENT,
    TECLA_GATEWAY_DISCOVERY_INVALID_CANDIDATE,
    TECLA_GATEWAY_DISCOVERY_BUFFER_TOO_SMALL,
} tecla_gateway_discovery_status_t;

tecla_gateway_discovery_status_t tecla_gateway_discovery_candidate_json(
    const tecla_gateway_discovery_candidate_t *candidate,
    char *output, size_t output_capacity, size_t *output_length);

#endif
