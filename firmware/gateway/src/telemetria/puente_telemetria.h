#ifndef TECLA_GATEWAY_TELEMETRY_BRIDGE_H
#define TECLA_GATEWAY_TELEMETRY_BRIDGE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "tecla_wire_v3.h"

#define TECLA_GATEWAY_TELEMETRY_MAX_NODES 10U
#define TECLA_GATEWAY_TELEMETRY_MAX_SENSORS 8U
#define TECLA_GATEWAY_TELEMETRY_MAX_READINGS TECLA_WIRE_V3_MAX_READINGS
#define TECLA_GATEWAY_TELEMETRY_MAX_MEASUREMENTS TECLA_WIRE_V3_MAX_MEASUREMENTS
#define TECLA_GATEWAY_TELEMETRY_MAX_UNIT 16U

typedef enum {
    TECLA_GATEWAY_ADMIN_UNKNOWN = 0,
    TECLA_GATEWAY_ADMIN_OPERATIONAL,
    TECLA_GATEWAY_ADMIN_INACTIVE,
    TECLA_GATEWAY_ADMIN_MAINTENANCE,
    TECLA_GATEWAY_ADMIN_RETIRED,
    TECLA_GATEWAY_ADMIN_FAULT
} tecla_gateway_admin_state_t;

typedef struct {
    uint32_t sensor_id;
    uint8_t slot_code;
    uint8_t administrative_state;
    // Índice del código estable de medición en radio; el índice 0 no se usa.
    uint32_t tipo_dato_ids[TECLA_GATEWAY_TELEMETRY_MAX_MEASUREMENTS + 1U];
} tecla_gateway_telemetry_sensor_map_t;

typedef struct {
    uint32_t dispositivo_id;
    uint32_t firmware_node_id;
    uint32_t sample_interval_seconds;
    uint8_t administrative_state;
    uint8_t sensor_count;
    tecla_gateway_telemetry_sensor_map_t sensors[TECLA_GATEWAY_TELEMETRY_MAX_SENSORS];
} tecla_gateway_telemetry_node_map_t;

typedef struct {
    bool valid;
    uint8_t manifest_revision[32];
    uint8_t assignment_revision[32];
    uint8_t node_count;
    tecla_gateway_telemetry_node_map_t nodes[TECLA_GATEWAY_TELEMETRY_MAX_NODES];
} tecla_gateway_telemetry_manifest_t;

typedef struct {
    uint32_t sensor_id;
    uint32_t tipo_dato_id;
    uint8_t slot_code;
    uint8_t measurement_code;
    float dato;
    char sensor_firmware_id[32];
    char unidad[TECLA_GATEWAY_TELEMETRY_MAX_UNIT];
} tecla_gateway_telemetry_api_reading_t;

typedef struct {
    uint32_t dispositivo_id;
    uint32_t firmware_node_id;
    uint32_t seq;
    uint64_t sample_uptime_ms;
    uint32_t sample_interval_seconds;
    uint8_t boot_id[16];
    uint8_t manifest_revision[32];
    uint8_t assignment_revision[32];
    uint8_t battery_percent;
    uint8_t reading_count;
    uint8_t skipped_local_count;
    tecla_gateway_telemetry_api_reading_t readings[TECLA_GATEWAY_TELEMETRY_MAX_READINGS];
} tecla_gateway_telemetry_api_batch_t;

typedef enum {
    TECLA_GATEWAY_TELEMETRY_MAP_OK = 0,
    TECLA_GATEWAY_TELEMETRY_MAP_LOCAL_ONLY,
    TECLA_GATEWAY_TELEMETRY_MAP_INVALID_ARGUMENT,
    TECLA_GATEWAY_TELEMETRY_MAP_INVALID_IDENTITY,
    TECLA_GATEWAY_TELEMETRY_MAP_NODE_NOT_FOUND,
    TECLA_GATEWAY_TELEMETRY_MAP_STALE_MANIFEST,
    TECLA_GATEWAY_TELEMETRY_MAP_NODE_NOT_OPERATIONAL,
    TECLA_GATEWAY_TELEMETRY_MAP_UNKNOWN_SLOT,
    TECLA_GATEWAY_TELEMETRY_MAP_UNKNOWN_MEASUREMENT,
    TECLA_GATEWAY_TELEMETRY_MAP_DUPLICATE_READING,
    TECLA_GATEWAY_TELEMETRY_MAP_INVALID_VALUE
} tecla_gateway_telemetry_map_status_t;

typedef enum {
    TECLA_GATEWAY_ITEM_ACCEPTED = 1,
    TECLA_GATEWAY_ITEM_DUPLICATE = 2,
    TECLA_GATEWAY_ITEM_REJECTED = 3
} tecla_gateway_telemetry_item_status_t;

typedef struct {
    uint32_t sensor_id;
    uint32_t tipo_dato_id;
    uint8_t status;
    char reason[48];
} tecla_gateway_telemetry_item_outcome_t;

// El código de medición se compara con nombre y unidad del catálogo API;
// nunca se deduce un ID SQL. Nombres y unidades forman parte del contrato.
uint8_t tecla_gateway_telemetry_measurement_code_from_catalog(
    const char *name, const char *unit);
const char *tecla_gateway_telemetry_measurement_unit(uint8_t measurement_code);
// Identidad estable del sensor en API -> ranura compacta de radio. El código 0
// indica que este firmware no admite ese ID lógico y no debe enviarlo.
// No reutilice una ranura publicada para otra identidad física.
uint8_t tecla_gateway_telemetry_slot_code_for_identity(
    const char *sensor_firmware_id);
bool tecla_gateway_telemetry_slot_identity(uint8_t slot_code,
    char *sensor_firmware_id, size_t sensor_capacity);
bool tecla_gateway_telemetry_manifest_refresh_same_revision(
    tecla_gateway_telemetry_manifest_t *cached,
    const tecla_gateway_telemetry_manifest_t *fresh,
    bool *changed);

tecla_gateway_telemetry_map_status_t tecla_gateway_telemetry_map_frame(
    const tecla_gateway_telemetry_manifest_t *manifest,
    const tecla_wire_v3_header_t *header,
    const tecla_wire_v3_telemetry_t *telemetry,
    tecla_gateway_telemetry_api_batch_t *batch);

// Confirma un resultado terminal por cada par (sensor_id,tipo_dato_id), sin
// elementos faltantes, extra ni repetidos.
bool tecla_gateway_telemetry_outcomes_complete(
    const tecla_gateway_telemetry_api_batch_t *batch,
    const tecla_gateway_telemetry_item_outcome_t *outcomes,
    size_t outcome_count);

// Serializa el cuerpo POST de la API con tamaño limitado. ID lógico y unidad
// se validan otra vez contra el registro antes de generar el JSON.
bool tecla_gateway_telemetry_build_json(
    const tecla_gateway_telemetry_api_batch_t *batch,
    char *output, size_t output_capacity, size_t *output_length);

const char *tecla_gateway_telemetry_map_status_name(
    tecla_gateway_telemetry_map_status_t status);

#endif
