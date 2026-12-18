#ifndef TECLA_GATEWAY_LOCAL_SERVER_H
#define TECLA_GATEWAY_LOCAL_SERVER_H

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "monitor_rssi.h"
#include "promedio_lecturas.h"
#include "cache_telemetria.h"
#include "configuracion_red_gateway.h"
#include "battery_cadence.h"

#define TECLA_LOCAL_SERVER_MAX_NODES 12U
#define TECLA_LOCAL_SERVER_MAX_READINGS TECLA_WIRE_V3_MAX_READINGS
#define TECLA_LOCAL_SERVER_MAX_CAPABILITIES TECLA_WIRE_V3_MAX_SLOTS
#define TECLA_LOCAL_SERVER_MAX_ASSIGNED_SENSORS TECLA_WIRE_V3_MAX_SLOTS
#define TECLA_LOCAL_SERVER_MAC_BYTES 6U
#define TECLA_LOCAL_SERVER_SENSOR_TEXT_CAPACITY 101U
#define TECLA_LOCAL_SERVER_ADMIN_TEXT_CAPACITY 32U

typedef enum {
    TECLA_LOCAL_REGISTRY_COMPILED_FALLBACK = 0,
    TECLA_LOCAL_REGISTRY_LAST_KNOWN_GOOD = 1,
    TECLA_LOCAL_REGISTRY_API_CURRENT = 2,
    TECLA_LOCAL_REGISTRY_INVALID_SNAPSHOT = 3,
    TECLA_LOCAL_REGISTRY_TEST_FIXTURE = 4
} tecla_gateway_local_registry_source_t;

typedef struct {
    uint32_t firmware_node_id;
    uint8_t mac[TECLA_LOCAL_SERVER_MAC_BYTES];
    bool has_mac;
} tecla_gateway_local_node_binding_t;

typedef struct {
    uint8_t slot_code;
    uint8_t measurement_code;
    uint8_t sensor_health;
    float value;
} tecla_gateway_local_reading_t;

typedef struct {
    bool valid;
    uint32_t firmware_node_id;
    uint8_t protocol_version;
    uint8_t effective_mode;
    uint8_t node_health;
    uint8_t battery_percent;
    uint16_t sample_interval_s;
    uint32_t sequence;
    uint8_t boot_id[16];
    uint64_t sample_uptime_ms;
    uint64_t received_monotonic_us;
    uint8_t reading_count;
    tecla_gateway_local_reading_t readings[TECLA_LOCAL_SERVER_MAX_READINGS];
} tecla_gateway_local_node_report_t;

typedef struct {
    bool valid;
    uint32_t firmware_node_id;
    uint8_t boot_id[16];
    uint32_t sequence;
    uint16_t battery_millivolts;
    uint8_t battery_percent;
    uint64_t received_monotonic_us;
} tecla_gateway_local_battery_report_t;

typedef struct {
    uint8_t slot_code;
    uint8_t measurement_count;
    uint8_t measurement_codes[TECLA_WIRE_V3_MAX_MEASUREMENTS];
} tecla_gateway_local_capability_t;

typedef struct {
    uint32_t sensor_id;
    uint8_t wire_slot_code; // 0 indica que no se conoce un mapeo activo del firmware.
    char sensor_firmware_id[TECLA_LOCAL_SERVER_SENSOR_TEXT_CAPACITY];
    char administrative_state[TECLA_LOCAL_SERVER_ADMIN_TEXT_CAPACITY];
} tecla_gateway_local_manifest_sensor_t;

typedef struct {
    uint32_t firmware_node_id;
    uint32_t sample_interval_seconds;
    uint32_t management_poll_interval_seconds;
    char administrative_state[TECLA_LOCAL_SERVER_ADMIN_TEXT_CAPACITY];
    bool fixed_power; // tipo_alimentacion "CORRIENTE_DIRECTA" en el manifiesto: la cadencia ignora la batería.
    uint8_t sensor_count;
    tecla_gateway_local_manifest_sensor_t sensors[TECLA_LOCAL_SERVER_MAX_ASSIGNED_SENSORS];
} tecla_gateway_local_manifest_node_t;

#define TECLA_LOCAL_AVERAGE_MAX_PAIRS \
    (TECLA_WIRE_V3_MAX_SLOTS * TECLA_WIRE_V3_MAX_MEASUREMENTS)
typedef struct {
    uint32_t firmware_node_id;
    uint8_t pair_count;
    uint8_t slot_codes[TECLA_LOCAL_AVERAGE_MAX_PAIRS];
    uint8_t measurement_codes[TECLA_LOCAL_AVERAGE_MAX_PAIRS];
} tecla_gateway_local_average_filter_t;

typedef struct {
    bool valid;
    uint32_t firmware_node_id;
    uint8_t boot_id[16];
    uint32_t wake_seq;
    uint8_t action;
    uint8_t stage;
    uint8_t reason;
    uint64_t updated_monotonic_us;
} tecla_gateway_local_management_t;

enum {
    TECLA_LOCAL_MANAGEMENT_NONE = 0,
    TECLA_LOCAL_MANAGEMENT_WAITING_NODE_ACK = 1,
    TECLA_LOCAL_MANAGEMENT_NODE_ACKNOWLEDGED = 2,
    TECLA_LOCAL_MANAGEMENT_NODE_REJECTED = 3,
    TECLA_LOCAL_MANAGEMENT_SAMPLE_RECEIVED = 4,
    TECLA_LOCAL_MANAGEMENT_TX_FAILED = 5,
    TECLA_LOCAL_MANAGEMENT_SAMPLE_BUFFER_FULL = 6
};

esp_err_t tecla_gateway_local_server_start(tecla_rssi_monitor_t *monitor,
                                           SemaphoreHandle_t monitor_mutex,
                                           tecla_gateway_reading_average_cache_t *average_cache,
                                           tecla_gateway_telemetry_cache_t *local_telemetry_cache,
                                           const uint32_t *firmware_node_ids,
                                           uint8_t node_count,
                                           const tecla_gateway_network_settings_t *network_settings);
/* true si el manifiesto marca el nodo con alimentación fija (corriente). Solo vive en
 * RAM: tras reiniciar el gateway vale false hasta la siguiente descarga del manifiesto. */
bool tecla_gateway_local_server_node_has_fixed_power(uint32_t firmware_node_id);
// SSID del punto de acceso activo y si viene de lo guardado en el gateway.
void tecla_gateway_local_server_set_ap_info(const char *ssid, bool custom);
esp_err_t tecla_gateway_local_server_get_battery_cadence_config(
    tecla_battery_cadence_config_t *config_out);
esp_err_t tecla_gateway_local_server_update_node_ids(const uint32_t *firmware_node_ids,
                                                     uint8_t node_count);
esp_err_t tecla_gateway_local_server_update_node_registry(
    const tecla_gateway_local_node_binding_t *nodes, uint8_t node_count,
    tecla_gateway_local_registry_source_t source);
esp_err_t tecla_gateway_local_server_record_manifest_node(
    const tecla_gateway_local_manifest_node_t *manifest_node);
esp_err_t tecla_gateway_local_server_record_node_report(
    const tecla_gateway_local_node_report_t *report);
esp_err_t tecla_gateway_local_server_record_battery_report(
    uint32_t firmware_node_id, const uint8_t boot_id[16], uint32_t sequence,
    uint16_t battery_millivolts, uint8_t battery_percent,
    uint64_t received_monotonic_us);
esp_err_t tecla_gateway_local_server_record_capabilities(
    uint32_t firmware_node_id, const uint8_t boot_id[16], uint32_t seq,
    const tecla_wire_v3_capabilities_t *capabilities,
    uint64_t received_monotonic_us);
esp_err_t tecla_gateway_local_server_record_management_instruction(
    uint32_t firmware_node_id, const uint8_t boot_id[16], uint32_t wake_seq,
    uint8_t action, uint8_t reason, bool sent, uint64_t sent_monotonic_us);
esp_err_t tecla_gateway_local_server_record_management_ack(
    uint32_t firmware_node_id, const uint8_t boot_id[16], uint32_t wake_seq,
    uint8_t action, uint8_t stage, uint8_t reason,
    uint64_t received_monotonic_us);
esp_err_t tecla_gateway_local_server_record_management_buffer_full(
    uint32_t firmware_node_id, const uint8_t boot_id[16], uint32_t wake_seq,
    uint64_t received_monotonic_us);
uint8_t tecla_gateway_local_server_sample_decision_reason(
    uint32_t firmware_node_id, uint8_t effective_mode,
    uint8_t battery_percent,
    uint64_t now_monotonic_us);
esp_err_t tecla_gateway_local_server_prepare_average_filter(
    uint32_t firmware_node_id, tecla_gateway_local_average_filter_t *filter);
void tecla_gateway_local_server_clear_node_reports(void);
void tecla_gateway_local_server_set_network_status(bool sta_connected);
// Registra una placa cuya MAC no está en el manifiesto y que intentó hablar
// con el gateway. Solo en RAM; sirve para verla sin internet.
void tecla_gateway_local_server_record_unregistered(const uint8_t mac[6],
    uint32_t reported_node_id, int8_t rssi_dbm, uint64_t now_us);

void tecla_gateway_local_server_set_queue_metrics(uint32_t radio_rx_dropped,
    uint8_t telemetry_pending, uint8_t telemetry_capacity,
    uint32_t telemetry_evicted);

#endif
