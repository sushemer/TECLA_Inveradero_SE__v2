#ifndef TECLA_GATEWAY_MANIFEST_CACHE_H
#define TECLA_GATEWAY_MANIFEST_CACHE_H

#include <stddef.h>
#include <stdint.h>

#include "registro_gateway.h"
#include "puente_telemetria.h"

#define TECLA_GATEWAY_MANIFEST_CACHE_MAX_NODES TECLA_GATEWAY_REGISTRY_MAX_NODES
#define TECLA_GATEWAY_MANIFEST_CACHE_MAX_SENSORS TECLA_GATEWAY_TELEMETRY_MAX_SENSORS
#define TECLA_GATEWAY_MANIFEST_CACHE_SIZE 3060U

typedef struct {
    uint32_t gateway_id;
    tecla_gateway_registry_snapshot_t registry;
    tecla_gateway_telemetry_manifest_t telemetry;
    uint32_t management_poll_interval_seconds[TECLA_GATEWAY_MANIFEST_CACHE_MAX_NODES];
} tecla_gateway_manifest_cache_t;

typedef enum {
    TECLA_GATEWAY_MANIFEST_CACHE_OK = 0,
    TECLA_GATEWAY_MANIFEST_CACHE_INVALID_ARGUMENT,
    TECLA_GATEWAY_MANIFEST_CACHE_INVALID_SNAPSHOT,
    TECLA_GATEWAY_MANIFEST_CACHE_BAD_FORMAT,
    TECLA_GATEWAY_MANIFEST_CACHE_BAD_CHECKSUM,
    TECLA_GATEWAY_MANIFEST_CACHE_BAD_VERSION,
    TECLA_GATEWAY_MANIFEST_CACHE_CAPACITY,
    TECLA_GATEWAY_MANIFEST_CACHE_GATEWAY_MISMATCH,
    TECLA_GATEWAY_MANIFEST_CACHE_NO_MEMORY
} tecla_gateway_manifest_cache_status_t;

tecla_gateway_manifest_cache_status_t tecla_gateway_manifest_cache_validate(
    const tecla_gateway_manifest_cache_t *cache, uint32_t expected_gateway_id);
tecla_gateway_manifest_cache_status_t tecla_gateway_manifest_cache_encode(
    const tecla_gateway_manifest_cache_t *cache, uint32_t expected_gateway_id,
    uint8_t output[TECLA_GATEWAY_MANIFEST_CACHE_SIZE]);
tecla_gateway_manifest_cache_status_t tecla_gateway_manifest_cache_decode(
    const uint8_t *data, size_t length, uint32_t expected_gateway_id,
    tecla_gateway_manifest_cache_t *cache_out);

#endif
