#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cJSON.h"
#include "esp_event.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_netif.h"
#include "esp_now.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "nvs_flash.h"
#include "sdkconfig.h"

#include "tecla_protocol.h"
#include "command_queue.h"
#include "rssi_monitor.h"
#include "local_server.h"
#include "gateway_api_url.h"
#include "gateway_network_settings.h"
#include "reading_average.h"
#if defined(CONFIG_TECLA_GATEWAY_WIRE_V3_RADIO) && CONFIG_TECLA_GATEWAY_WIRE_V3_RADIO
#include "discovery_candidate.h"
#include "command_wire_bridge.h"
#include "tecla_wire_v3.h"
#include "gateway_dispatch.h"
#include "gateway_registry.h"
#include "gateway_registry_nvs.h"
#include "gateway_manifest_cache.h"
#include "gateway_manifest_cache_nvs.h"
#include "telemetry_bridge.h"
#include "manifest_config_builder.h"
#endif

#if __has_include("gateway_config.local.h")
#include "gateway_config.local.h"
#else
#include "gateway_config.example.h"
#endif

#ifndef TECLA_GATEWAY_API_BASE_URL
#define TECLA_GATEWAY_API_BASE_URL CONFIG_TECLA_GATEWAY_API_BASE_URL
#endif
#ifndef TECLA_GATEWAY_V3_BINDING_COUNT
#define TECLA_GATEWAY_V3_BINDING_COUNT 0U
#endif
#ifndef TECLA_GATEWAY_V3_BINDINGS_INITIALIZER
#define TECLA_GATEWAY_V3_BINDINGS_INITIALIZER \
    { {0U, {0U, 0U, 0U, 0U, 0U, 0U}} }
#endif
#ifndef TECLA_GATEWAY_SQL_ID
#define TECLA_GATEWAY_SQL_ID 0U
#endif
#ifndef TECLA_GATEWAY_API_KEY
#define TECLA_GATEWAY_API_KEY ""
#endif

#define TECLA_GATEWAY_LEGACY_READINGS_PATH "/lecturas"
#define TECLA_GATEWAY_API_URL_CAPACITY 256U

#define WIFI_CONNECTED_BIT BIT0
#define WIFI_CONNECT_TIMEOUT_MS 60000U
#define GATEWAY_QUEUE_LENGTH 8U
#define GATEWAY_V3_RX_QUEUE_LENGTH 32U
#define GATEWAY_CANDIDATE_QUEUE_LENGTH 8U
#define GATEWAY_MANIFEST_RESPONSE_CAPACITY 24576U
#define GATEWAY_MANIFEST_REFRESH_MS 60000U
#define GATEWAY_CANDIDATE_RETRY_MS 30000U
#define GATEWAY_TELEMETRY_RETRY_MS 5000U
#define GATEWAY_TELEMETRY_REQUEST_CAPACITY 4096U
#define GATEWAY_TELEMETRY_RESPONSE_CAPACITY 8192U
#define GATEWAY_MANIFEST_HISTORY_SLOTS 3U
#define HTTP_TIMEOUT_MS 5000
#define WIFI_RETRY_DELAY_MS 500U

#ifndef TECLA_GATEWAY_LOCAL_AP_SSID
#define TECLA_GATEWAY_LOCAL_AP_SSID "TECLA-Gateway"
#endif
#ifndef TECLA_GATEWAY_LOCAL_AP_PASSWORD
#define TECLA_GATEWAY_LOCAL_AP_PASSWORD "CAMBIAR_CLAVE_AP_123"
#endif

static const char *TAG = "gateway";
static EventGroupHandle_t wifi_events;
static QueueHandle_t telemetry_queue;
static tecla_rssi_monitor_t rssi_monitor;
static SemaphoreHandle_t rssi_mutex;
#if defined(CONFIG_TECLA_GATEWAY_WIRE_V3_RADIO) && CONFIG_TECLA_GATEWAY_WIRE_V3_RADIO
static tecla_gateway_reading_average_cache_t gateway_average_cache;
#endif
static int wifi_retries;
static bool local_ap_only_mode;
static bool sta_credentials_configured;
static tecla_gateway_network_settings_t network_settings;
static uint32_t last_sequence[5];
static bool sequence_valid[5];

#if defined(CONFIG_TECLA_GATEWAY_WIRE_V3_RADIO) && CONFIG_TECLA_GATEWAY_WIRE_V3_RADIO
typedef struct {
    uint8_t source_mac[ESP_NOW_ETH_ALEN];
    int8_t rssi_dbm;
    uint64_t captured_monotonic_us;
    uint16_t frame_len;
    uint8_t frame[TECLA_WIRE_V3_MAX_FRAME_SIZE];
} gateway_v3_rx_item_t;

static const tecla_wire_v3_binding_t gateway_v3_bindings[] =
    TECLA_GATEWAY_V3_BINDINGS_INITIALIZER;
static tecla_wire_v3_gateway_dispatch_t gateway_v3_dispatch;
static QueueHandle_t gateway_v3_rx_queue;
static QueueHandle_t gateway_candidate_queue;
static SemaphoreHandle_t gateway_v3_mutex;
static bool gateway_v3_ready;
static tecla_gateway_registry_snapshot_t gateway_registry_snapshot;
static bool gateway_registry_snapshot_found;
static bool gateway_registry_snapshot_invalid;
static bool gateway_manifest_cache_found;
static tecla_gateway_local_manifest_node_t gateway_manifest_local_nodes[TECLA_GATEWAY_REGISTRY_MAX_NODES];
static tecla_gateway_local_manifest_node_t gateway_manifest_local_nodes_staging[TECLA_GATEWAY_REGISTRY_MAX_NODES];
static tecla_gateway_telemetry_manifest_t gateway_telemetry_manifest_history[GATEWAY_MANIFEST_HISTORY_SLOTS];
static tecla_gateway_telemetry_manifest_t gateway_telemetry_manifest_staging;
static tecla_gateway_manifest_cache_t gateway_manifest_cache_staging;
static int gateway_telemetry_current_manifest_slot = -1;
typedef struct {
    bool valid;
    uint32_t firmware_node_id;
    uint8_t boot_id[16];
    uint32_t seq;
    uint8_t manifest_revision[32];
    uint8_t assignment_revision[32];
} gateway_pending_manifest_ack_t;
static gateway_pending_manifest_ack_t gateway_pending_manifest_acks[TECLA_GATEWAY_REGISTRY_MAX_NODES];
#endif

typedef struct {
    uint8_t source_mac[ESP_NOW_ETH_ALEN];
    int8_t rssi_dbm;
    uint64_t captured_monotonic_us;
    tecla_telemetria_t telemetry;
} queued_telemetry_t;

static const uint8_t node2_mac[ESP_NOW_ETH_ALEN] = TECLA_GATEWAY_NODE2_MAC;
static const uint8_t node4_mac[ESP_NOW_ETH_ALEN] = TECLA_GATEWAY_NODE4_MAC;

static bool mac_configurada(const uint8_t mac[ESP_NOW_ETH_ALEN])
{
    for (size_t i = 0; i < ESP_NOW_ETH_ALEN; ++i) if (mac[i] != 0U) return true;
    return false;
}

static const uint8_t *mac_autorizada(uint32_t id_nodo)
{
    if (id_nodo == 2U && mac_configurada(node2_mac)) return node2_mac;
    if (id_nodo == 4U && mac_configurada(node4_mac)) return node4_mac;
    return NULL;
}

#if defined(CONFIG_TECLA_GATEWAY_WIRE_V3_RADIO) && CONFIG_TECLA_GATEWAY_WIRE_V3_RADIO
typedef struct {
    char *body;
    size_t capacity;
    size_t length;
    bool overflow;
} gateway_manifest_http_body_t;

static esp_err_t recibir_manifest_http(esp_http_client_event_t *event)
{
    if (event == NULL || event->user_data == NULL) return ESP_OK;
    gateway_manifest_http_body_t *body = event->user_data;
    if (event->event_id != HTTP_EVENT_ON_DATA || event->data_len <= 0) return ESP_OK;
    const size_t incoming = (size_t)event->data_len;
    if (incoming >= body->capacity - body->length) {
        body->overflow = true;
        return ESP_ERR_INVALID_SIZE;
    }
    memcpy(body->body + body->length, event->data, incoming);
    body->length += incoming;
    body->body[body->length] = '\0';
    return ESP_OK;
}

static bool json_u32(cJSON *value, bool allow_zero, uint32_t *out)
{
    if (!cJSON_IsNumber(value) || out == NULL || !isfinite(value->valuedouble) ||
        floor(value->valuedouble) != value->valuedouble || value->valuedouble < 0.0 ||
        value->valuedouble > 4294967295.0 || (!allow_zero && value->valuedouble == 0.0)) return false;
    *out = (uint32_t)value->valuedouble;
    return true;
}

static int hex_digit(char value)
{
    if (value >= '0' && value <= '9') return value - '0';
    if (value >= 'a' && value <= 'f') return value - 'a' + 10;
    if (value >= 'A' && value <= 'F') return value - 'A' + 10;
    return -1;
}

static bool hash_from_json(cJSON *value, uint8_t out[32])
{
    if (!cJSON_IsString(value) || value->valuestring == NULL || strlen(value->valuestring) != 64U)
        return false;
    for (size_t i = 0U; i < 32U; ++i) {
        const int high = hex_digit(value->valuestring[i * 2U]);
        const int low = hex_digit(value->valuestring[(i * 2U) + 1U]);
        if (high < 0 || low < 0) return false;
        out[i] = (uint8_t)((high << 4) | low);
    }
    return true;
}

static bool json_text_copy(cJSON *value, char *out, size_t capacity)
{
    if (!cJSON_IsString(value) || value->valuestring == NULL || out == NULL ||
        capacity == 0U) return false;
    const size_t length = strlen(value->valuestring);
    if (length == 0U || length >= capacity) return false;
    memcpy(out, value->valuestring, length + 1U);
    return true;
}

static uint8_t manifest_sensor_wire_slot(const char *sensor_firmware_id,
                                         const char *channel)
{
    if (sensor_firmware_id == NULL || channel == NULL) return 0U;
    if (strcmp(sensor_firmware_id, "dht22-1") == 0 &&
        strcmp(channel, "gpio4") == 0) return 0x01U;
    if (strcmp(sensor_firmware_id, "veml7700-1") == 0 &&
        strcmp(channel, "i2c0:0x10") == 0) return 0x02U;
    /* Soil-probe slot codes remain unavailable until the ADS1115 driver and
     * calibrated measurement path are active in a firmware profile. */
    return 0U;
}

static uint8_t map_administrative_state(const char *state, bool is_sensor)
{
    if (state == NULL) return TECLA_GATEWAY_ADMIN_UNKNOWN;
    if (strcmp(state, "OPERATIVO") == 0 ||
        (is_sensor && strcmp(state, "ACTIVO") == 0))
        return TECLA_GATEWAY_ADMIN_OPERATIONAL;
    if (strcmp(state, "INACTIVO") == 0) return TECLA_GATEWAY_ADMIN_INACTIVE;
    if (strcmp(state, "EN MANTENIMIENTO") == 0) return TECLA_GATEWAY_ADMIN_MAINTENANCE;
    if (is_sensor && strcmp(state, "RETIRADO") == 0)
        return TECLA_GATEWAY_ADMIN_RETIRED;
    if (strcmp(state, "FALLANDO") == 0) return TECLA_GATEWAY_ADMIN_FAULT;
    return TECLA_GATEWAY_ADMIN_UNKNOWN;
}

static const char *manifest_administrative_state_name(uint8_t state)
{
    switch (state) {
    case TECLA_GATEWAY_ADMIN_OPERATIONAL: return "OPERATIVO";
    case TECLA_GATEWAY_ADMIN_INACTIVE: return "INACTIVO";
    case TECLA_GATEWAY_ADMIN_MAINTENANCE: return "EN MANTENIMIENTO";
    case TECLA_GATEWAY_ADMIN_RETIRED: return "RETIRADO";
    case TECLA_GATEWAY_ADMIN_FAULT: return "FALLANDO";
    default: return "DESCONOCIDO";
    }
}

static bool manifest_cache_to_local_nodes(
    const tecla_gateway_manifest_cache_t *cache,
    tecla_gateway_local_manifest_node_t *local_nodes)
{
    if (cache == NULL || local_nodes == NULL ||
        cache->telemetry.node_count > TECLA_GATEWAY_REGISTRY_MAX_NODES)
        return false;
    memset(local_nodes, 0,
        sizeof(*local_nodes) * TECLA_GATEWAY_REGISTRY_MAX_NODES);
    for (uint8_t i = 0U; i < cache->telemetry.node_count; ++i) {
        const tecla_gateway_telemetry_node_map_t *node = &cache->telemetry.nodes[i];
        tecla_gateway_local_manifest_node_t *local_node = &local_nodes[i];
        local_node->firmware_node_id = node->firmware_node_id;
        local_node->sample_interval_seconds = node->sample_interval_seconds;
        local_node->management_poll_interval_seconds =
            cache->management_poll_interval_seconds[i];
        (void)snprintf(local_node->administrative_state,
            sizeof(local_node->administrative_state), "%s",
            manifest_administrative_state_name(node->administrative_state));
        local_node->sensor_count = node->sensor_count;
        for (uint8_t j = 0U; j < node->sensor_count; ++j) {
            const tecla_gateway_telemetry_sensor_map_t *sensor = &node->sensors[j];
            tecla_gateway_local_manifest_sensor_t *local_sensor =
                &local_node->sensors[j];
            local_sensor->sensor_id = sensor->sensor_id;
            local_sensor->wire_slot_code = sensor->slot_code;
            (void)snprintf(local_sensor->administrative_state,
                sizeof(local_sensor->administrative_state), "%s",
                manifest_administrative_state_name(sensor->administrative_state));
            if (!tecla_gateway_telemetry_slot_identity(sensor->slot_code,
                    local_sensor->sensor_firmware_id,
                    sizeof(local_sensor->sensor_firmware_id),
                    local_sensor->channel, sizeof(local_sensor->channel))) {
                (void)snprintf(local_sensor->sensor_firmware_id,
                    sizeof(local_sensor->sensor_firmware_id),
                    "slot-v3-%u", (unsigned)sensor->slot_code);
                (void)snprintf(local_sensor->channel,
                    sizeof(local_sensor->channel), "No disponible en la copia local");
            }
        }
    }
    return true;
}

static bool make_manifest_cache(uint32_t gateway_id,
    const tecla_gateway_registry_snapshot_t *snapshot,
    const tecla_gateway_telemetry_manifest_t *telemetry_manifest,
    const tecla_gateway_local_manifest_node_t *local_nodes,
    tecla_gateway_manifest_cache_t *cache)
{
    if (snapshot == NULL || telemetry_manifest == NULL || local_nodes == NULL ||
        cache == NULL) return false;
    memset(cache, 0, sizeof(*cache));
    cache->gateway_id = gateway_id;
    cache->registry = *snapshot;
    cache->telemetry = *telemetry_manifest;
    for (uint8_t i = 0U; i < snapshot->node_count; ++i)
        cache->management_poll_interval_seconds[i] =
            local_nodes[i].management_poll_interval_seconds;
    return tecla_gateway_manifest_cache_validate(cache, gateway_id) ==
        TECLA_GATEWAY_MANIFEST_CACHE_OK;
}

static bool manifest_to_registry(const char *json, size_t json_length,
                                 tecla_gateway_registry_snapshot_t *snapshot,
                                 tecla_gateway_telemetry_manifest_t *telemetry_manifest,
                                 tecla_gateway_local_manifest_node_t *local_nodes)
{
    if (json == NULL || snapshot == NULL || telemetry_manifest == NULL ||
        local_nodes == NULL || json_length == 0U) return false;
    memset(snapshot, 0, sizeof(*snapshot));
    memset(telemetry_manifest, 0, sizeof(*telemetry_manifest));
    memset(local_nodes, 0,
           sizeof(*local_nodes) * TECLA_GATEWAY_REGISTRY_MAX_NODES);
    cJSON *root = cJSON_Parse(json);
    if (!cJSON_IsObject(root)) { cJSON_Delete(root); return false; }
    uint32_t schema_version = 0U;
    uint32_t gateway_id = 0U;
    cJSON *nodes = cJSON_GetObjectItemCaseSensitive(root, "nodes");
    const bool header_valid = json_u32(cJSON_GetObjectItemCaseSensitive(root, "schema_version"), false, &schema_version) &&
        schema_version == 1U &&
        json_u32(cJSON_GetObjectItemCaseSensitive(root, "gateway_id"), false, &gateway_id) &&
        gateway_id == (uint32_t)TECLA_GATEWAY_SQL_ID && cJSON_IsArray(nodes) &&
        hash_from_json(cJSON_GetObjectItemCaseSensitive(root, "manifest_revision"), snapshot->manifest_revision) &&
        hash_from_json(cJSON_GetObjectItemCaseSensitive(root, "assignment_revision"), snapshot->assignment_revision);
    if (!header_valid) { cJSON_Delete(root); return false; }
    memcpy(telemetry_manifest->manifest_revision, snapshot->manifest_revision, 32U);
    memcpy(telemetry_manifest->assignment_revision, snapshot->assignment_revision, 32U);
    const int count = cJSON_GetArraySize(nodes);
    if (count < 0 || count > (int)TECLA_GATEWAY_REGISTRY_MAX_NODES) { cJSON_Delete(root); return false; }
    snapshot->node_count = (uint8_t)count;
    telemetry_manifest->node_count = (uint8_t)count;
    int index = 0;
    cJSON *node = NULL;
    cJSON_ArrayForEach(node, nodes) {
        uint32_t dispositivo_id = 0U;
        uint32_t firmware_node_id = 0U;
        uint32_t sample_interval = 0U;
        uint32_t management_poll_interval = 0U;
        cJSON *mac = cJSON_GetObjectItemCaseSensitive(node, "mac_address");
        cJSON *sensors = cJSON_GetObjectItemCaseSensitive(node, "sensores");
        tecla_gateway_local_manifest_node_t local_node = {0};
        if (!cJSON_IsObject(node) ||
            !json_u32(cJSON_GetObjectItemCaseSensitive(node, "nodo_id"), false, &dispositivo_id) ||
            !json_u32(cJSON_GetObjectItemCaseSensitive(node, "firmware_node_id"), false, &firmware_node_id) ||
            !json_u32(cJSON_GetObjectItemCaseSensitive(node, "intervalo_lectura_segundos"), false, &sample_interval) ||
            sample_interval > 86400U ||
            !json_u32(cJSON_GetObjectItemCaseSensitive(node, "management_poll_interval_seconds"), false, &management_poll_interval) ||
            management_poll_interval < 60U || management_poll_interval > 86400U ||
            !cJSON_IsString(mac) || mac->valuestring == NULL ||
            !tecla_gateway_registry_parse_mac(mac->valuestring, snapshot->nodes[index].mac)) {
            cJSON_Delete(root);
            return false;
        }
        const int sensor_count = cJSON_GetArraySize(sensors);
        if (!cJSON_IsArray(sensors) || sensor_count < 0 ||
            sensor_count > (int)TECLA_LOCAL_SERVER_MAX_ASSIGNED_SENSORS ||
            !json_text_copy(cJSON_GetObjectItemCaseSensitive(node, "estado_administrativo"),
                local_node.administrative_state,
                sizeof(local_node.administrative_state)) ||
            map_administrative_state(local_node.administrative_state, false) ==
                TECLA_GATEWAY_ADMIN_UNKNOWN) {
            cJSON_Delete(root);
            return false;
        }
        tecla_gateway_telemetry_node_map_t *node_map =
            &telemetry_manifest->nodes[index];
        node_map->dispositivo_id = dispositivo_id;
        node_map->firmware_node_id = firmware_node_id;
        node_map->sample_interval_seconds = sample_interval;
        node_map->administrative_state = map_administrative_state(
            local_node.administrative_state, false);
        local_node.firmware_node_id = firmware_node_id;
        local_node.sample_interval_seconds = sample_interval;
        local_node.management_poll_interval_seconds = management_poll_interval;
        local_node.sensor_count = (uint8_t)sensor_count;
        int sensor_index = 0;
        cJSON *sensor = NULL;
        cJSON_ArrayForEach(sensor, sensors) {
            tecla_gateway_local_manifest_sensor_t *local_sensor =
                &local_node.sensors[sensor_index];
            tecla_gateway_telemetry_sensor_map_t *sensor_map =
                &node_map->sensors[sensor_index];
            if (!cJSON_IsObject(sensor) ||
                !json_u32(cJSON_GetObjectItemCaseSensitive(sensor, "sensor_id"), false,
                          &local_sensor->sensor_id) ||
                !json_text_copy(cJSON_GetObjectItemCaseSensitive(sensor, "sensor_firmware_id"),
                    local_sensor->sensor_firmware_id,
                    sizeof(local_sensor->sensor_firmware_id)) ||
                !json_text_copy(cJSON_GetObjectItemCaseSensitive(sensor, "canal"),
                    local_sensor->channel, sizeof(local_sensor->channel)) ||
                !json_text_copy(cJSON_GetObjectItemCaseSensitive(sensor, "estado_administrativo"),
                    local_sensor->administrative_state,
                    sizeof(local_sensor->administrative_state)) ||
                map_administrative_state(local_sensor->administrative_state, true) ==
                    TECLA_GATEWAY_ADMIN_UNKNOWN) {
                cJSON_Delete(root);
                return false;
            }
            local_sensor->wire_slot_code = manifest_sensor_wire_slot(
                local_sensor->sensor_firmware_id, local_sensor->channel);
            sensor_map->sensor_id = local_sensor->sensor_id;
            sensor_map->slot_code = local_sensor->wire_slot_code;
            sensor_map->administrative_state = map_administrative_state(
                local_sensor->administrative_state, true);
            cJSON *measurements = cJSON_GetObjectItemCaseSensitive(sensor, "mediciones");
            const int measurement_count = cJSON_GetArraySize(measurements);
            if (!cJSON_IsArray(measurements) || measurement_count < 0 ||
                measurement_count > (int)TECLA_GATEWAY_TELEMETRY_MAX_MEASUREMENTS) {
                cJSON_Delete(root);
                return false;
            }
            cJSON *measurement = NULL;
            cJSON_ArrayForEach(measurement, measurements) {
                uint32_t tipo_dato_id = 0U;
                char measurement_name[64] = {0};
                char unit[TECLA_GATEWAY_TELEMETRY_MAX_UNIT] = {0};
                if (!cJSON_IsObject(measurement) ||
                    !json_u32(cJSON_GetObjectItemCaseSensitive(measurement, "tipo_dato_id"),
                        false, &tipo_dato_id) ||
                    !json_text_copy(cJSON_GetObjectItemCaseSensitive(measurement, "tipo_dato"),
                        measurement_name, sizeof(measurement_name)) ||
                    !json_text_copy(cJSON_GetObjectItemCaseSensitive(measurement, "unidad"),
                        unit, sizeof(unit))) {
                    cJSON_Delete(root);
                    return false;
                }
                const uint8_t measurement_code =
                    tecla_gateway_telemetry_measurement_code_from_catalog(
                        measurement_name, unit);
                if (measurement_code != 0U) {
                    uint32_t *mapped_type_id =
                        &sensor_map->tipo_dato_ids[measurement_code];
                    if (*mapped_type_id != 0U && *mapped_type_id != tipo_dato_id) {
                        cJSON_Delete(root);
                        return false;
                    }
                    *mapped_type_id = tipo_dato_id;
                }
            }
            ++sensor_index;
        }
        snapshot->nodes[index].firmware_node_id = firmware_node_id;
        local_nodes[index] = local_node;
        ++index;
    }
    cJSON_Delete(root);
    telemetry_manifest->valid = true;
    return tecla_gateway_registry_validate(snapshot) == TECLA_GATEWAY_REGISTRY_OK;
}

static void actualizar_inventario_manifest_local(
    const tecla_gateway_local_manifest_node_t *local_nodes, uint8_t count)
{
    if (local_nodes == NULL || count > TECLA_GATEWAY_REGISTRY_MAX_NODES) return;
    for (uint8_t i = 0U; i < count; ++i) {
        const esp_err_t err = tecla_gateway_local_server_record_manifest_node(
            &local_nodes[i]);
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "No se pudo mostrar inventario del nodo %lu en página local (%s)",
                (unsigned long)local_nodes[i].firmware_node_id,
                esp_err_to_name(err));
        }
    }
}
#endif

static void agregar_id_local(uint32_t *ids, uint8_t *count, uint32_t firmware_node_id)
{
    if (ids == NULL || count == NULL || firmware_node_id == 0U || *count >= 12U) return;
    for (uint8_t i = 0U; i < *count; ++i) if (ids[i] == firmware_node_id) return;
    ids[(*count)++] = firmware_node_id;
}

static uint8_t construir_ids_locales(uint32_t ids[12])
{
    if (ids == NULL) return 0U;
    memset(ids, 0, 12U * sizeof(ids[0]));
    uint8_t count = 0U;
#if defined(CONFIG_TECLA_GATEWAY_WIRE_V3_RADIO) && CONFIG_TECLA_GATEWAY_WIRE_V3_RADIO
    if (!gateway_registry_snapshot_invalid) {
        const tecla_wire_v3_binding_t *bindings = gateway_registry_snapshot_found
            ? gateway_registry_snapshot.nodes : gateway_v3_bindings;
        const uint8_t binding_count = gateway_registry_snapshot_found
            ? gateway_registry_snapshot.node_count : (uint8_t)TECLA_GATEWAY_V3_BINDING_COUNT;
        for (uint8_t i = 0U; i < binding_count && i < TECLA_GATEWAY_REGISTRY_MAX_NODES; ++i)
            agregar_id_local(ids, &count, bindings[i].firmware_node_id);
    }
    if (mac_configurada(node2_mac)) agregar_id_local(ids, &count, 2U);
    if (mac_configurada(node4_mac)) agregar_id_local(ids, &count, 4U);
#else
    agregar_id_local(ids, &count, 2U);
    agregar_id_local(ids, &count, 4U);
#endif
    return count;
}

static void agregar_binding_pagina(tecla_gateway_local_node_binding_t *nodes,
                                   uint8_t *count, uint32_t firmware_node_id,
                                   const uint8_t *mac)
{
    if (nodes == NULL || count == NULL || firmware_node_id == 0U) return;
    for (uint8_t i = 0U; i < *count; ++i) {
        if (nodes[i].firmware_node_id != firmware_node_id) continue;
        if (mac != NULL) {
            memcpy(nodes[i].mac, mac, TECLA_LOCAL_SERVER_MAC_BYTES);
            nodes[i].has_mac = true;
        }
        return;
    }
    if (*count >= TECLA_LOCAL_SERVER_MAX_NODES) return;
    tecla_gateway_local_node_binding_t *entry = &nodes[(*count)++];
    memset(entry, 0, sizeof(*entry));
    entry->firmware_node_id = firmware_node_id;
    if (mac != NULL) {
        memcpy(entry->mac, mac, TECLA_LOCAL_SERVER_MAC_BYTES);
        entry->has_mac = true;
    }
}

static esp_err_t actualizar_registro_pagina_local(
    tecla_gateway_local_registry_source_t requested_source)
{
    tecla_gateway_local_node_binding_t nodes[TECLA_LOCAL_SERVER_MAX_NODES] = {0};
    uint8_t count = 0U;
    tecla_gateway_local_registry_source_t source = requested_source;
#if defined(CONFIG_TECLA_GATEWAY_WIRE_V3_RADIO) && CONFIG_TECLA_GATEWAY_WIRE_V3_RADIO
    if (gateway_registry_snapshot_invalid) {
        source = TECLA_LOCAL_REGISTRY_INVALID_SNAPSHOT;
    } else if (gateway_registry_snapshot_found) {
        if (requested_source == TECLA_LOCAL_REGISTRY_COMPILED_FALLBACK)
            source = TECLA_LOCAL_REGISTRY_LAST_KNOWN_GOOD;
        for (uint8_t i = 0U; i < gateway_registry_snapshot.node_count; ++i) {
            agregar_binding_pagina(nodes, &count,
                gateway_registry_snapshot.nodes[i].firmware_node_id,
                gateway_registry_snapshot.nodes[i].mac);
        }
    } else if (!gateway_registry_snapshot_invalid) {
        for (uint8_t i = 0U; i < TECLA_GATEWAY_V3_BINDING_COUNT; ++i) {
            agregar_binding_pagina(nodes, &count, gateway_v3_bindings[i].firmware_node_id,
                                   gateway_v3_bindings[i].mac);
        }
    }
#endif
    for (uint32_t id = 2U; id <= 4U; id += 2U) {
        const uint8_t *mac = mac_autorizada(id);
#if defined(CONFIG_TECLA_GATEWAY_WIRE_V3_RADIO) && CONFIG_TECLA_GATEWAY_WIRE_V3_RADIO
        if (!gateway_registry_snapshot_invalid &&
            !gateway_registry_snapshot_found && mac != NULL)
            agregar_binding_pagina(nodes, &count, id, mac);
#else
        agregar_binding_pagina(nodes, &count, id, mac);
#endif
    }
    return tecla_gateway_local_server_update_node_registry(nodes, count, source);
}

static void wifi_event_handler(void *arg, esp_event_base_t event_base,
                               int32_t event_id, void *event_data)
{
    (void)arg;
    (void)event_data;
    if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_START) {
        if (!local_ap_only_mode && sta_credentials_configured) esp_wifi_connect();
    } else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED) {
        xEventGroupClearBits(wifi_events, WIFI_CONNECTED_BIT);
        tecla_gateway_local_server_set_network_status(false);
        if (!local_ap_only_mode) {
            wifi_retries++;
            ESP_LOGW(TAG, "Wi-Fi STA desconectado; reintento %d", wifi_retries);
            esp_wifi_connect();
        }
    } else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        wifi_retries = 0;
        xEventGroupSetBits(wifi_events, WIFI_CONNECTED_BIT);
        tecla_gateway_local_server_set_network_status(true);
    }
}

static esp_err_t iniciar_wifi(void)
{
    sta_credentials_configured = network_settings.wifi_ssid[0] != '\0';
    local_ap_only_mode = !sta_credentials_configured;
    wifi_events = xEventGroupCreate();
    if (wifi_events == NULL) return ESP_ERR_NO_MEM;
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_sta();
    esp_netif_create_default_wifi_ap();

    const wifi_init_config_t init_config = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&init_config));
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID,
                                               wifi_event_handler, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP,
                                               wifi_event_handler, NULL));

    wifi_config_t wifi_config = {0};
    const size_t ssid_length = strlen(network_settings.wifi_ssid);
    if (ssid_length > sizeof(wifi_config.sta.ssid)) return ESP_ERR_INVALID_SIZE;
    memcpy(wifi_config.sta.ssid, network_settings.wifi_ssid, ssid_length);
    memcpy(wifi_config.sta.password, network_settings.wifi_password,
           strlen(network_settings.wifi_password) + 1U);
    wifi_config.sta.threshold.authmode = WIFI_AUTH_WPA2_PSK;
    wifi_config_t ap_config = {0};
    snprintf((char *)ap_config.ap.ssid, sizeof(ap_config.ap.ssid), "%s",
             TECLA_GATEWAY_LOCAL_AP_SSID);
    snprintf((char *)ap_config.ap.password, sizeof(ap_config.ap.password), "%s",
             TECLA_GATEWAY_LOCAL_AP_PASSWORD);
    ap_config.ap.ssid_len = (uint8_t)strlen((const char *)ap_config.ap.ssid);
    ap_config.ap.channel = TECLA_GATEWAY_ESPNOW_CHANNEL;
    ap_config.ap.max_connection = 4U;
    ap_config.ap.authmode = WIFI_AUTH_WPA2_PSK;
    if (strlen(TECLA_GATEWAY_LOCAL_AP_PASSWORD) < 8U) return ESP_ERR_INVALID_ARG;
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_APSTA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &ap_config));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi_config));
    ESP_ERROR_CHECK(esp_wifi_start());
    ESP_ERROR_CHECK(esp_wifi_set_ps(WIFI_PS_NONE));

    uint32_t local_node_ids[12] = {0U};
    const uint8_t local_node_count = construir_ids_locales(local_node_ids);
    ESP_ERROR_CHECK(tecla_gateway_local_server_start(&rssi_monitor, rssi_mutex,
#if defined(CONFIG_TECLA_GATEWAY_WIRE_V3_RADIO) && CONFIG_TECLA_GATEWAY_WIRE_V3_RADIO
        &gateway_average_cache,
#else
        NULL,
#endif
        local_node_ids, local_node_count, &network_settings,
        TECLA_GATEWAY_LOCAL_AP_PASSWORD));
    const esp_err_t local_registry_err = actualizar_registro_pagina_local(
        TECLA_LOCAL_REGISTRY_COMPILED_FALLBACK);
    if (local_registry_err != ESP_OK)
        ESP_LOGW(TAG, "La página conserva su lista inicial; no se actualizó el origen del registro (%s)",
                 esp_err_to_name(local_registry_err));
#if defined(CONFIG_TECLA_GATEWAY_WIRE_V3_RADIO) && CONFIG_TECLA_GATEWAY_WIRE_V3_RADIO
    if (gateway_manifest_cache_found && gateway_telemetry_current_manifest_slot >= 0)
        actualizar_inventario_manifest_local(gateway_manifest_local_nodes,
            gateway_registry_snapshot.node_count);
#endif
    tecla_gateway_local_server_set_network_status(
        (xEventGroupGetBits(wifi_events) & WIFI_CONNECTED_BIT) != 0U);
    ESP_LOGI(TAG, "Página de diagnóstico local disponible en http://192.168.4.1/");

    uint8_t channel = 0U;
    wifi_second_chan_t second_channel = WIFI_SECOND_CHAN_NONE;
    if (local_ap_only_mode) {
        ESP_LOGI(TAG, "Sin SSID de router; gateway en modo local/offline, sin conexión STA");
        ESP_ERROR_CHECK(esp_wifi_get_channel(&channel, &second_channel));
        if (channel != TECLA_GATEWAY_ESPNOW_CHANNEL) return ESP_ERR_INVALID_STATE;
        return ESP_OK;
    }
    const EventBits_t bits = xEventGroupWaitBits(wifi_events, WIFI_CONNECTED_BIT,
        pdFALSE, pdTRUE, pdMS_TO_TICKS(WIFI_CONNECT_TIMEOUT_MS));
    if ((bits & WIFI_CONNECTED_BIT) == 0U) {
        ESP_LOGW(TAG, "STA sin conexión en timeout; se bloquea reconexión automática para proteger el canal ESP-NOW %u",
                 (unsigned)TECLA_GATEWAY_ESPNOW_CHANNEL);
        local_ap_only_mode = true;
        tecla_gateway_local_server_set_network_status(false);
        ESP_ERROR_CHECK(esp_wifi_stop());
        ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_APSTA));
        ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &ap_config));
        ESP_ERROR_CHECK(esp_wifi_start());
        ESP_ERROR_CHECK(esp_wifi_get_channel(&channel, &second_channel));
        if (channel != TECLA_GATEWAY_ESPNOW_CHANNEL) return ESP_ERR_INVALID_STATE;
        return ESP_OK;
    }

    ESP_ERROR_CHECK(esp_wifi_get_channel(&channel, &second_channel));
    if (channel != TECLA_GATEWAY_ESPNOW_CHANNEL) {
        ESP_LOGW(TAG, "Router en canal %u; ESP-NOW requiere %u. Se conserva AP+STA local y ESP-NOW; se pausa reconexión STA/backend",
                 (unsigned)channel, (unsigned)TECLA_GATEWAY_ESPNOW_CHANNEL);
        local_ap_only_mode = true;
        tecla_gateway_local_server_set_network_status(false);
        (void)esp_wifi_disconnect();
        ESP_ERROR_CHECK(esp_wifi_stop());
        ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_APSTA));
        ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &ap_config));
        ESP_ERROR_CHECK(esp_wifi_start());
        xEventGroupClearBits(wifi_events, WIFI_CONNECTED_BIT);
        ESP_ERROR_CHECK(esp_wifi_get_channel(&channel, &second_channel));
        if (channel != TECLA_GATEWAY_ESPNOW_CHANNEL) return ESP_ERR_INVALID_STATE;
        return ESP_OK;
    }
    ESP_LOGI(TAG, "Wi-Fi conectado; canal ESP-NOW %u; API central %s",
             (unsigned)channel, network_settings.api_base_url[0] == '\0' ? "desactivada" : "configurada");
    return ESP_OK;
}

static bool trama_valida(const tecla_telemetria_t *packet, int len)
{
    if (packet == NULL || len != sizeof(*packet) ||
        packet->encabezado.version_protocolo != TECLA_VERSION_PROTOCOLO ||
        packet->encabezado.tipo != TECLA_TRAMA_TELEMETRIA ||
        packet->encabezado.tamano_carga != sizeof(*packet) - sizeof(packet->encabezado) ||
        (packet->encabezado.id_nodo != 2U && packet->encabezado.id_nodo != 4U) ||
        packet->cantidad_lecturas == 0U || packet->cantidad_lecturas > TECLA_MAX_LECTURAS) {
        return false;
    }
    return true;
}

static void recibir_telemetria(const esp_now_recv_info_t *info,
                               const uint8_t *data, int len)
{
    if (info == NULL || info->src_addr == NULL || data == NULL || len <= 0) return;
#if defined(CONFIG_TECLA_GATEWAY_WIRE_V3_RADIO) && CONFIG_TECLA_GATEWAY_WIRE_V3_RADIO
    if (data[0] == TECLA_WIRE_V3_VERSION) {
        if (!gateway_v3_ready || info->rx_ctrl == NULL ||
            len > (int)TECLA_WIRE_V3_MAX_FRAME_SIZE) return;
        gateway_v3_rx_item_t item = {0};
        memcpy(item.source_mac, info->src_addr, ESP_NOW_ETH_ALEN);
        item.rssi_dbm = (int8_t)info->rx_ctrl->rssi;
        item.captured_monotonic_us = (uint64_t)esp_timer_get_time();
        item.frame_len = (uint16_t)len;
        memcpy(item.frame, data, (size_t)len);
        /* Wi-Fi callback context: enqueue only; parsing/dispatch occurs in a task. */
        (void)xQueueSend(gateway_v3_rx_queue, &item, 0U);
        return;
    }
#endif
    if (info->rx_ctrl == NULL || len != sizeof(tecla_telemetria_t)) return;

    tecla_telemetria_t packet;
    memcpy(&packet, data, sizeof(packet));
    if (!trama_valida(&packet, len)) {
        ESP_LOGW(TAG, "Trama ESP-NOW inválida; descartada");
        return;
    }
    const uint8_t *expected_mac = mac_autorizada(packet.encabezado.id_nodo);
    if (expected_mac == NULL || memcmp(info->src_addr, expected_mac, ESP_NOW_ETH_ALEN) != 0) {
        ESP_LOGW(TAG, "MAC " MACSTR " no autorizada para nodo %lu; agréguela al gateway_config.local.h",
                 MAC2STR(info->src_addr), (unsigned long)packet.encabezado.id_nodo);
        return;
    }

    queued_telemetry_t queued = {0};
    memcpy(queued.source_mac, info->src_addr, ESP_NOW_ETH_ALEN);
    queued.rssi_dbm = (int8_t)info->rx_ctrl->rssi;
    queued.captured_monotonic_us = (uint64_t)esp_timer_get_time();
    queued.telemetry = packet;
    if (xQueueSend(telemetry_queue, &queued, 0) != pdTRUE) {
        ESP_LOGW(TAG, "FIFO llena; secuencia %lu descartada sin ACK",
                 (unsigned long)packet.encabezado.secuencia);
    }
}

#if defined(CONFIG_TECLA_GATEWAY_WIRE_V3_RADIO) && CONFIG_TECLA_GATEWAY_WIRE_V3_RADIO
static bool enviar_ack_v3(void *context, const uint8_t destination_mac[6],
                          const uint8_t *frame, size_t frame_len)
{
    (void)context;
    return esp_now_send(destination_mac, frame, frame_len) == ESP_OK;
}

static void registrar_rssi_v3(const gateway_v3_rx_item_t *item,
                              uint32_t firmware_node_id)
{
    if (item == NULL || rssi_mutex == NULL ||
        xSemaphoreTake(rssi_mutex, pdMS_TO_TICKS(100)) != pdTRUE) return;
    (void)tecla_rssi_monitor_record(&rssi_monitor, firmware_node_id,
        item->rssi_dbm, item->captured_monotonic_us);
    xSemaphoreGive(rssi_mutex);
}

/* Caller holds gateway_v3_mutex so node settings and API hashes come from one
 * manifest snapshot. Unknown sensor mappings are not enabled at the node. */
static bool construir_config_manifest_v3(
    uint32_t firmware_node_id, tecla_wire_v3_manifest_config_t *configuration_out)
{
    if (configuration_out == NULL || gateway_telemetry_current_manifest_slot < 0 ||
        gateway_telemetry_current_manifest_slot >= (int)GATEWAY_MANIFEST_HISTORY_SLOTS)
        return false;
    const tecla_gateway_telemetry_manifest_t *manifest =
        &gateway_telemetry_manifest_history[gateway_telemetry_current_manifest_slot];
    if (!manifest->valid) return false;
    const tecla_gateway_local_manifest_node_t *local_node = NULL;
    for (uint8_t i = 0U; i < TECLA_GATEWAY_REGISTRY_MAX_NODES; ++i) {
        if (gateway_manifest_local_nodes[i].firmware_node_id == firmware_node_id) {
            local_node = &gateway_manifest_local_nodes[i];
            break;
        }
    }
    if (local_node == NULL ||
        local_node->sensor_count > TECLA_LOCAL_SERVER_MAX_ASSIGNED_SENSORS)
        return false;

    tecla_gateway_manifest_node_view_t node = {0};
    node.sample_interval_seconds = local_node->sample_interval_seconds;
    node.management_poll_interval_seconds =
        local_node->management_poll_interval_seconds;
    node.administrative_state = map_administrative_state(
        local_node->administrative_state, false);
    node.slot_count = local_node->sensor_count;
    for (uint8_t i = 0U; i < local_node->sensor_count; ++i) {
        node.slots[i].slot_code = local_node->sensors[i].wire_slot_code;
        node.slots[i].administrative_state = map_administrative_state(
            local_node->sensors[i].administrative_state, true);
    }
    return tecla_gateway_manifest_config_build(&node,
        manifest->manifest_revision, manifest->assignment_revision,
        configuration_out) == TECLA_GATEWAY_MANIFEST_CONFIG_OK;
}

static bool enviar_config_manifest_v3(
    const gateway_v3_rx_item_t *item,
    const tecla_wire_v3_header_t *heartbeat_header,
    const tecla_wire_v3_manifest_config_t *configuration)
{
    if (item == NULL || heartbeat_header == NULL || configuration == NULL)
        return false;
    tecla_wire_v3_header_t header = *heartbeat_header;
    header.type = TECLA_WIRE_V3_MANIFEST_CONFIG;
    tecla_wire_v3_message_t message = {0};
    message.manifest_config = *configuration;
    uint8_t frame[TECLA_WIRE_V3_MAX_FRAME_SIZE];
    size_t frame_len = 0U;
    if (tecla_wire_v3_encode_typed(&header, &message, frame, sizeof(frame),
            &frame_len) != TECLA_WIRE_V3_OK)
        return false;
    if (esp_now_send(item->source_mac, frame, frame_len) != ESP_OK) return false;

    for (uint8_t i = 0U; i < gateway_v3_dispatch.binding_count; ++i) {
        const tecla_wire_v3_binding_t *binding = &gateway_v3_dispatch.bindings[i];
        if (binding->firmware_node_id != heartbeat_header->firmware_node_id ||
            memcmp(binding->mac, item->source_mac, ESP_NOW_ETH_ALEN) != 0) continue;
        gateway_pending_manifest_ack_t *pending = &gateway_pending_manifest_acks[i];
        pending->valid = true;
        pending->firmware_node_id = heartbeat_header->firmware_node_id;
        memcpy(pending->boot_id, heartbeat_header->boot_id, sizeof(pending->boot_id));
        pending->seq = heartbeat_header->seq;
        memcpy(pending->manifest_revision, configuration->manifest_revision, 32U);
        memcpy(pending->assignment_revision, configuration->assignment_revision, 32U);
        return true;
    }
    return false;
}

static bool aceptar_ack_manifest_v3(
    const gateway_v3_rx_item_t *item,
    const tecla_wire_v3_header_t *header,
    const tecla_wire_v3_manifest_ack_t *ack)
{
    if (item == NULL || header == NULL || ack == NULL || gateway_v3_mutex == NULL ||
        xSemaphoreTake(gateway_v3_mutex, pdMS_TO_TICKS(250)) != pdTRUE)
        return false;
    bool accepted = false;
    for (uint8_t i = 0U; i < gateway_v3_dispatch.binding_count; ++i) {
        const tecla_wire_v3_binding_t *binding = &gateway_v3_dispatch.bindings[i];
        gateway_pending_manifest_ack_t *pending = &gateway_pending_manifest_acks[i];
        if (!pending->valid || binding->firmware_node_id != header->firmware_node_id ||
            pending->firmware_node_id != header->firmware_node_id ||
            memcmp(binding->mac, item->source_mac, ESP_NOW_ETH_ALEN) != 0 ||
            memcmp(pending->boot_id, header->boot_id, sizeof(pending->boot_id)) != 0 ||
            pending->seq != header->seq ||
            memcmp(pending->manifest_revision, ack->manifest_revision, 32U) != 0 ||
            memcmp(pending->assignment_revision, ack->assignment_revision, 32U) != 0)
            continue;
        accepted = true;
        if (ack->stage == 1U && ack->reason == 0U) pending->valid = false;
        break;
    }
    xSemaphoreGive(gateway_v3_mutex);
    return accepted;
}

static bool average_manifest_filter(void *context, uint32_t firmware_node_id,
                                    uint8_t slot_code, uint8_t measurement_code)
{
    const tecla_gateway_local_average_filter_t *filter = context;
    if (filter == NULL || filter->firmware_node_id != firmware_node_id) return false;
    for (uint8_t i = 0U; i < filter->pair_count; ++i)
        if (filter->slot_codes[i] == slot_code &&
            filter->measurement_codes[i] == measurement_code) return true;
    return false;
}

static void procesar_command_ack_v3(const gateway_v3_rx_item_t *item,
                                    const tecla_wire_v3_header_t *header,
                                    const tecla_wire_v3_command_ack_t *wire_ack)
{
    if (item == NULL || header == NULL || wire_ack == NULL) return;
    bool authorized = false;
    if (gateway_v3_mutex != NULL &&
        xSemaphoreTake(gateway_v3_mutex, pdMS_TO_TICKS(250)) == pdTRUE) {
        authorized = tecla_wire_v3_gateway_is_bound(&gateway_v3_dispatch,
            header->firmware_node_id, item->source_mac);
        xSemaphoreGive(gateway_v3_mutex);
    }
    if (!authorized) {
        ESP_LOGW(TAG, "COMMAND_ACK descartado: ID %lu/MAC no está vinculado",
            (unsigned long)header->firmware_node_id);
        return;
    }

    tecla_gateway_command_t command = {0};
    tecla_gateway_command_ack_t queue_ack = {0};
    esp_err_t err = tecla_gateway_command_queue_peek(&command);
    if (err == ESP_OK && memcmp(command.command_id, wire_ack->command_id,
            TECLA_GATEWAY_COMMAND_ID_BYTES) == 0) {
        if (!tecla_gateway_command_wire_ack_to_queue(
                &command, header, wire_ack, &queue_ack)) {
            ESP_LOGW(TAG, "COMMAND_ACK de la orden activa no coincide con nodo/revisión/etapa");
            return;
        }
        err = tecla_gateway_command_queue_mark_result(command.queue_sequence,
                                                       &queue_ack);
        if (err == ESP_OK) {
            registrar_rssi_v3(item, header->firmware_node_id);
            ESP_LOGI(TAG, "COMMAND_ACK persistido: nodo %lu, etapa %u, seq %lu; pendiente de reporte HTTP durable",
                (unsigned long)header->firmware_node_id,
                (unsigned)wire_ack->stage, (unsigned long)header->seq);
        } else {
            ESP_LOGW(TAG, "COMMAND_ACK correlacionado pero no persistido en cola (%s)",
                esp_err_to_name(err));
        }
        return;
    }

    uint8_t deadletter_count = 0U;
    if (tecla_gateway_command_queue_get_deadletter_count(&deadletter_count) != ESP_OK)
        return;
    for (uint8_t i = 0U; i < deadletter_count; ++i) {
        memset(&command, 0, sizeof(command));
        if (tecla_gateway_command_queue_peek_deadletter(i, &command) != ESP_OK ||
            memcmp(command.command_id, wire_ack->command_id,
                   TECLA_GATEWAY_COMMAND_ID_BYTES) != 0) continue;
        if (!tecla_gateway_command_wire_ack_to_queue(
                &command, header, wire_ack, &queue_ack) ||
            (queue_ack.state != TECLA_GATEWAY_CMD_APPLIED &&
             queue_ack.state != TECLA_GATEWAY_CMD_REJECTED)) {
            ESP_LOGW(TAG, "COMMAND_ACK tardío no coincide con tombstone o no es terminal");
            return;
        }
        err = tecla_gateway_command_queue_mark_late_result(&queue_ack);
        if (err == ESP_OK) {
            registrar_rssi_v3(item, header->firmware_node_id);
            ESP_LOGI(TAG, "COMMAND_ACK terminal tardío persistido para nodo %lu; pendiente de reporte HTTP durable",
                (unsigned long)header->firmware_node_id);
        } else {
            ESP_LOGW(TAG, "COMMAND_ACK tardío no persistido (%s)", esp_err_to_name(err));
        }
        return;
    }
    ESP_LOGW(TAG, "COMMAND_ACK sin orden activa ni tombstone correlacionado; ignorado");
}

static void procesar_v3_gateway(void *arg)
{
    (void)arg;
    gateway_v3_rx_item_t item;
    for (;;) {
        if (xQueueReceive(gateway_v3_rx_queue, &item, portMAX_DELAY) != pdTRUE) continue;
        tecla_wire_v3_frame_view_t received;
        const bool decoded = tecla_wire_v3_decode(item.frame, item.frame_len,
                                                   &received) == TECLA_WIRE_V3_OK;
        if (!decoded) {
            ESP_LOGW(TAG, "Frame v3 malformado descartado");
            continue;
        }
        tecla_wire_v3_dispatch_status_t result = TECLA_WIRE_V3_DISPATCH_INVALID_ARGUMENT;
        tecla_wire_v3_header_t typed_header = {0};
        tecla_wire_v3_message_t typed_message = {0};
        const bool typed = tecla_wire_v3_decode_typed(item.frame, item.frame_len,
            &typed_header, &typed_message) == TECLA_WIRE_V3_OK;
        if (!typed) continue;

        if (received.header.type == TECLA_WIRE_V3_CAPABILITIES) {
            tecla_wire_v3_header_t cap_header;
            tecla_wire_v3_capabilities_t capabilities;
            bool candidate_id_is_unbound = false;
            if (gateway_v3_mutex != NULL &&
                xSemaphoreTake(gateway_v3_mutex, portMAX_DELAY) == pdTRUE) {
                result = tecla_wire_v3_gateway_observe_capabilities(
                    &gateway_v3_dispatch, item.source_mac, item.frame,
                    item.frame_len, &cap_header, &capabilities);
                if (result == TECLA_WIRE_V3_DISPATCH_UNAUTHORIZED) {
                    candidate_id_is_unbound = true;
                    for (uint8_t i = 0U; i < gateway_v3_dispatch.binding_count; ++i) {
                        if (gateway_v3_dispatch.bindings[i].firmware_node_id ==
                            typed_header.firmware_node_id) {
                            candidate_id_is_unbound = false;
                            break;
                        }
                    }
                }
                xSemaphoreGive(gateway_v3_mutex);
            }
            if (result == TECLA_WIRE_V3_DISPATCH_ACCEPTED) {
                registrar_rssi_v3(&item, cap_header.firmware_node_id);
                const esp_err_t cap_err = tecla_gateway_local_server_record_capabilities(
                    cap_header.firmware_node_id, cap_header.boot_id, cap_header.seq,
                    &capabilities, item.captured_monotonic_us);
                if (cap_err != ESP_OK && cap_err != ESP_ERR_INVALID_STATE)
                    ESP_LOGW(TAG, "Capacidades del nodo %lu no actualizadas en página local (%s)",
                        (unsigned long)cap_header.firmware_node_id, esp_err_to_name(cap_err));
            } else if (result == TECLA_WIRE_V3_DISPATCH_UNAUTHORIZED &&
                       candidate_id_is_unbound) {
                tecla_gateway_discovery_candidate_t candidate = {0};
                candidate.firmware_node_id = typed_header.firmware_node_id;
                memcpy(candidate.mac, item.source_mac, sizeof(candidate.mac));
                memcpy(candidate.boot_id, typed_header.boot_id, sizeof(candidate.boot_id));
                candidate.capabilities = typed_message.capabilities;
                if (gateway_candidate_queue != NULL &&
                    xQueueSend(gateway_candidate_queue, &candidate, 0U) == pdTRUE) {
                    ESP_LOGI(TAG, "Nodo candidato observado (sin vincular): ID técnico %lu; requiere confirmación en la plataforma",
                        (unsigned long)candidate.firmware_node_id);
                } else {
                    ESP_LOGW(TAG, "No se pudo encolar candidato ID %lu; se requiere otro anuncio del nodo",
                        (unsigned long)candidate.firmware_node_id);
                }
            } else if (result == TECLA_WIRE_V3_DISPATCH_UNAUTHORIZED) {
                ESP_LOGW(TAG, "Anuncio del ID %lu llegó desde una MAC distinta a la vinculada; no se crea candidato automático",
                    (unsigned long)typed_header.firmware_node_id);
            }
        } else if (received.header.type == TECLA_WIRE_V3_HEARTBEAT) {
            uint8_t decision_reason =
                tecla_gateway_local_server_sample_decision_reason(
                typed_header.firmware_node_id, typed_message.heartbeat.effective_mode,
                item.captured_monotonic_us);
            uint8_t response_action = 0U;
            uint8_t response_reason = 0U;
            bool manifest_ready = false;
            bool manifest_matches = false;
            bool config_sent = false;
            bool heartbeat_authorized = false;
            tecla_wire_v3_manifest_config_t manifest_config = {0};
            if (gateway_v3_mutex != NULL &&
                xSemaphoreTake(gateway_v3_mutex, portMAX_DELAY) == pdTRUE) {
                heartbeat_authorized = tecla_wire_v3_gateway_is_bound(
                    &gateway_v3_dispatch, typed_header.firmware_node_id,
                    item.source_mac);
                if (heartbeat_authorized) {
                    manifest_ready = construir_config_manifest_v3(
                        typed_header.firmware_node_id, &manifest_config);
                }
                if (manifest_ready) {
                    if (manifest_config.effective_mode == 2U) {
                        decision_reason = TECLA_WIRE_V3_REASON_NODE_INACTIVE;
                    } else if (manifest_config.effective_mode == 3U) {
                        decision_reason = TECLA_WIRE_V3_REASON_NODE_MAINTENANCE;
                    } else if (!tecla_gateway_manifest_config_has_enabled_slots(
                                   &manifest_config)) {
                        decision_reason = TECLA_WIRE_V3_REASON_NO_ENABLED_SENSORS;
                    }
                    manifest_matches =
                        memcmp(typed_message.heartbeat.manifest_revision_applied,
                            manifest_config.manifest_revision, 32U) == 0 &&
                        memcmp(typed_message.heartbeat.assignment_revision_applied,
                            manifest_config.assignment_revision, 32U) == 0;
                    if (!manifest_matches) {
                        config_sent = enviar_config_manifest_v3(&item, &typed_header,
                                                                &manifest_config);
                    } else {
                        result = tecla_wire_v3_gateway_dispatch_management(
                            &gateway_v3_dispatch, item.source_mac, item.frame,
                            item.frame_len, decision_reason, &response_action,
                            &response_reason, enviar_ack_v3, NULL);
                    }
                }
                xSemaphoreGive(gateway_v3_mutex);
            }
            if (!heartbeat_authorized) {
                ESP_LOGW(TAG, "Heartbeat v3 no autorizado para ID %lu y MAC de origen; no se envía configuración",
                         (unsigned long)typed_header.firmware_node_id);
                continue;
            }
            if (!manifest_ready) {
                ESP_LOGW(TAG, "Nodo %lu despierto, pero no hay manifiesto válido para sincronizarlo; no se solicita medición",
                         (unsigned long)typed_header.firmware_node_id);
                continue;
            }
            if (!manifest_matches) {
                ESP_LOGI(TAG, "Nodo %lu: manifiesto desactualizado; configuración %s, medición aplazada hasta ACK y heartbeat actualizado",
                    (unsigned long)typed_header.firmware_node_id,
                    config_sent ? "enviada" : "pendiente de reintento");
                continue;
            }
            if (result == TECLA_WIRE_V3_DISPATCH_ACCEPTED ||
                result == TECLA_WIRE_V3_DISPATCH_DUPLICATE) {
                const bool request_sample =
                    response_action == TECLA_WIRE_V3_SAMPLE_REQUEST;
                registrar_rssi_v3(&item, typed_header.firmware_node_id);
                const esp_err_t status_err = tecla_gateway_local_server_record_management_instruction(
                    typed_header.firmware_node_id, typed_header.boot_id,
                    typed_header.seq, response_action, response_reason, true,
                    item.captured_monotonic_us);
                if (status_err != ESP_OK && status_err != ESP_ERR_NOT_FOUND)
                    ESP_LOGW(TAG, "No se registró instrucción local del nodo %lu (%s)",
                        (unsigned long)typed_header.firmware_node_id, esp_err_to_name(status_err));
                ESP_LOGI(TAG, "Gateway respondió al nodo %lu despierto: %s (seq %lu)",
                    (unsigned long)typed_header.firmware_node_id,
                    request_sample ? "solicitar lectura" : "no medir",
                    (unsigned long)typed_header.seq);
            } else if (result == TECLA_WIRE_V3_DISPATCH_ACK_TX_FAILED) {
                (void)tecla_gateway_local_server_record_management_instruction(
                    typed_header.firmware_node_id, typed_header.boot_id,
                    typed_header.seq, response_action, response_reason, false,
                    item.captured_monotonic_us);
            }
        } else if (received.header.type == TECLA_WIRE_V3_MANIFEST_ACK) {
            if (aceptar_ack_manifest_v3(&item, &typed_header,
                    &typed_message.manifest_ack)) {
                registrar_rssi_v3(&item, typed_header.firmware_node_id);
                ESP_LOGI(TAG, "Nodo %lu confirmó etapa %u del manifiesto (seq %lu)",
                    (unsigned long)typed_header.firmware_node_id,
                    (unsigned)typed_message.manifest_ack.stage,
                    (unsigned long)typed_header.seq);
            } else {
                ESP_LOGW(TAG, "ACK de manifiesto no correlacionado; ignorado");
            }
        } else if (received.header.type == TECLA_WIRE_V3_MANAGEMENT_ACK) {
            tecla_wire_v3_header_t ack_header;
            tecla_wire_v3_management_ack_t management_ack;
            if (gateway_v3_mutex != NULL &&
                xSemaphoreTake(gateway_v3_mutex, portMAX_DELAY) == pdTRUE) {
                result = tecla_wire_v3_gateway_accept_management_ack(
                    &gateway_v3_dispatch, item.source_mac, item.frame,
                    item.frame_len, &ack_header, &management_ack);
                xSemaphoreGive(gateway_v3_mutex);
            }
            if (result == TECLA_WIRE_V3_DISPATCH_ACCEPTED) {
                registrar_rssi_v3(&item, ack_header.firmware_node_id);
                const esp_err_t ack_err = tecla_gateway_local_server_record_management_ack(
                    ack_header.firmware_node_id, ack_header.boot_id, ack_header.seq,
                    management_ack.action, management_ack.stage,
                    management_ack.reason, item.captured_monotonic_us);
                if (ack_err != ESP_OK && ack_err != ESP_ERR_INVALID_STATE)
                    ESP_LOGW(TAG, "ACK de gestión no actualizado localmente (%s)", esp_err_to_name(ack_err));
            }
        } else if (received.header.type == TECLA_WIRE_V3_COMMAND_ACK) {
            procesar_command_ack_v3(&item, &typed_header,
                                    &typed_message.command_ack);
        } else if (received.header.type == TECLA_WIRE_V3_TELEMETRY) {
            if (gateway_v3_mutex != NULL &&
                xSemaphoreTake(gateway_v3_mutex, portMAX_DELAY) == pdTRUE) {
                result = tecla_wire_v3_gateway_dispatch_frame(&gateway_v3_dispatch,
                    item.source_mac, item.frame, item.frame_len, enviar_ack_v3, NULL);
                xSemaphoreGive(gateway_v3_mutex);
            }
            const bool local_diagnostic_candidate =
                result == TECLA_WIRE_V3_DISPATCH_ACCEPTED ||
                result == TECLA_WIRE_V3_DISPATCH_CACHE_FULL ||
                result == TECLA_WIRE_V3_DISPATCH_ACK_TX_FAILED;
            tecla_gateway_local_average_filter_t average_filter = {0};
            if (local_diagnostic_candidate) {
                const esp_err_t filter_err =
                    tecla_gateway_local_server_prepare_average_filter(
                        typed_header.firmware_node_id, &average_filter);
                if (filter_err != ESP_OK) {
                    /* An unavailable inventory filter must fail closed. */
                    average_filter.firmware_node_id = typed_header.firmware_node_id;
                    average_filter.pair_count = 0U;
                }
            }
            if (local_diagnostic_candidate ||
                result == TECLA_WIRE_V3_DISPATCH_DUPLICATE) {
                registrar_rssi_v3(&item, typed_header.firmware_node_id);
                if (local_diagnostic_candidate && rssi_mutex != NULL &&
                    xSemaphoreTake(rssi_mutex, portMAX_DELAY) == pdTRUE) {
                    const tecla_gateway_average_status_t average_status =
                        tecla_gateway_reading_average_record_frame_filtered(
                            &gateway_average_cache, item.frame, item.frame_len,
                            item.captured_monotonic_us, average_manifest_filter,
                            &average_filter);
                    xSemaphoreGive(rssi_mutex);
                    if (average_status != TECLA_AVERAGE_OK &&
                        average_status != TECLA_AVERAGE_DUPLICATE &&
                        average_status != TECLA_AVERAGE_NO_ELIGIBLE_READINGS) {
                        ESP_LOGW(TAG, "Muestra v3 no agregada (%u); RSSI y cola raw permanecen independientes",
                                 (unsigned)average_status);
                    }
                }
            }
        }

        if (received.header.type == TECLA_WIRE_V3_TELEMETRY &&
            (result == TECLA_WIRE_V3_DISPATCH_ACCEPTED ||
             result == TECLA_WIRE_V3_DISPATCH_CACHE_FULL ||
             result == TECLA_WIRE_V3_DISPATCH_ACK_TX_FAILED)) {
            tecla_wire_v3_header_t report_header;
            tecla_wire_v3_message_t message;
            if (tecla_wire_v3_decode_typed(item.frame, item.frame_len,
                    &report_header, &message) == TECLA_WIRE_V3_OK &&
                report_header.type == TECLA_WIRE_V3_TELEMETRY) {
                const tecla_wire_v3_telemetry_t *telemetry = &message.telemetry;
                tecla_gateway_local_node_report_t report = {0};
                report.firmware_node_id = report_header.firmware_node_id;
                report.protocol_version = TECLA_WIRE_V3_VERSION;
                report.effective_mode = telemetry->effective_mode;
                report.node_health = telemetry->node_health;
                report.battery_percent = telemetry->battery_percent;
                report.sample_interval_s = telemetry->sample_interval_s;
                report.sequence = report_header.seq;
                memcpy(report.boot_id, report_header.boot_id, sizeof(report.boot_id));
                report.sample_uptime_ms = telemetry->sample_uptime_ms;
                report.received_monotonic_us = item.captured_monotonic_us;
                report.reading_count = telemetry->reading_count;
                for (uint8_t i = 0U; i < telemetry->reading_count; ++i) {
                    report.readings[i].slot_code = telemetry->readings[i].slot_code;
                    report.readings[i].measurement_code = telemetry->readings[i].measurement_code;
                    report.readings[i].sensor_health = telemetry->readings[i].sensor_health;
                    report.readings[i].value = telemetry->readings[i].value;
                }
                const esp_err_t report_err =
                    tecla_gateway_local_server_record_node_report(&report);
                if (report_err != ESP_OK && report_err != ESP_ERR_NOT_FOUND)
                    ESP_LOGW(TAG, "No se actualizó el último reporte local v3 del nodo %lu (%s)",
                        (unsigned long)report.firmware_node_id, esp_err_to_name(report_err));
                if (result == TECLA_WIRE_V3_DISPATCH_CACHE_FULL) {
                    const esp_err_t full_err =
                        tecla_gateway_local_server_record_management_buffer_full(
                            report.firmware_node_id, report.boot_id, report.sequence,
                            report.received_monotonic_us);
                    if (full_err != ESP_OK && full_err != ESP_ERR_INVALID_STATE)
                        ESP_LOGW(TAG, "La página local no registró la cola llena (%s)",
                                 esp_err_to_name(full_err));
                }
            }
        }
        if (received.header.type == TECLA_WIRE_V3_TELEMETRY &&
            result != TECLA_WIRE_V3_DISPATCH_ACCEPTED &&
            result != TECLA_WIRE_V3_DISPATCH_DUPLICATE) {
            ESP_LOGW(TAG, "Frame v3 descartado/pendiente (%u); no se confirma a central",
                     (unsigned)result);
        }
    }
}
#endif

static esp_err_t agregar_peer(const uint8_t mac[ESP_NOW_ETH_ALEN])
{
    if (!mac_configurada(mac)) return ESP_OK;
    esp_now_peer_info_t peer = {0};
    memcpy(peer.peer_addr, mac, ESP_NOW_ETH_ALEN);
    peer.channel = TECLA_GATEWAY_ESPNOW_CHANNEL;
    peer.ifidx = WIFI_IF_STA;
    peer.encrypt = false;
    esp_err_t err = esp_now_add_peer(&peer);
    return err == ESP_ERR_ESPNOW_EXIST ? ESP_OK : err;
}

#if defined(CONFIG_TECLA_GATEWAY_WIRE_V3_RADIO) && CONFIG_TECLA_GATEWAY_WIRE_V3_RADIO
static bool snapshot_contiene_mac(const tecla_gateway_registry_snapshot_t *snapshot,
                                  const uint8_t mac[ESP_NOW_ETH_ALEN])
{
    for (uint8_t i = 0U; snapshot != NULL && i < snapshot->node_count; ++i)
        if (memcmp(snapshot->nodes[i].mac, mac, ESP_NOW_ETH_ALEN) == 0) return true;
    return false;
}

static bool map_hash_equal(const tecla_gateway_telemetry_manifest_t *left,
                           const tecla_gateway_telemetry_manifest_t *right)
{
    return left != NULL && right != NULL && left->valid && right->valid &&
        memcmp(left->manifest_revision, right->manifest_revision, 32U) == 0 &&
        memcmp(left->assignment_revision, right->assignment_revision, 32U) == 0;
}

static bool dispatch_queue_references_manifest(
    const tecla_gateway_telemetry_manifest_t *manifest)
{
    for (uint8_t i = 0U; i < gateway_v3_dispatch.queue_count; ++i) {
        const tecla_wire_v3_buffered_telemetry_t *item =
            &gateway_v3_dispatch.queue[i];
        tecla_wire_v3_header_t header;
        tecla_wire_v3_message_t message;
        if (tecla_wire_v3_decode_typed(item->frame, item->frame_len,
                &header, &message) == TECLA_WIRE_V3_OK &&
            header.type == TECLA_WIRE_V3_TELEMETRY &&
            memcmp(message.telemetry.manifest_revision,
                   manifest->manifest_revision, 32U) == 0 &&
            memcmp(message.telemetry.assignment_revision,
                   manifest->assignment_revision, 32U) == 0)
            return true;
    }
    return false;
}

static int select_manifest_history_slot(
    const tecla_gateway_telemetry_manifest_t *candidate)
{
    for (uint8_t i = 0U; i < GATEWAY_MANIFEST_HISTORY_SLOTS; ++i)
        if (map_hash_equal(&gateway_telemetry_manifest_history[i], candidate))
            return (int)i;
    for (uint8_t i = 0U; i < GATEWAY_MANIFEST_HISTORY_SLOTS; ++i)
        if (!gateway_telemetry_manifest_history[i].valid) return (int)i;

    /* A frame may still be waiting in the RX task, before entering the
     * dispatch FIFO. Keep every historical map until that task drains. */
    if (gateway_v3_rx_queue != NULL &&
        uxQueueMessagesWaiting(gateway_v3_rx_queue) != 0U) return -1;
    for (uint8_t i = 0U; i < GATEWAY_MANIFEST_HISTORY_SLOTS; ++i) {
        if ((int)i == gateway_telemetry_current_manifest_slot) continue;
        if (!dispatch_queue_references_manifest(
                &gateway_telemetry_manifest_history[i])) return (int)i;
    }
    return -1;
}

static esp_err_t aplicar_manifest_runtime(
    const tecla_gateway_registry_snapshot_t *snapshot,
    const tecla_gateway_telemetry_manifest_t *telemetry_manifest,
    const tecla_gateway_local_manifest_node_t *local_nodes)
{
    if (snapshot == NULL || telemetry_manifest == NULL || local_nodes == NULL ||
        !telemetry_manifest->valid ||
        telemetry_manifest->node_count != snapshot->node_count ||
        memcmp(telemetry_manifest->manifest_revision, snapshot->manifest_revision, 32U) != 0 ||
        memcmp(telemetry_manifest->assignment_revision, snapshot->assignment_revision, 32U) != 0 ||
        tecla_gateway_registry_validate(snapshot) != TECLA_GATEWAY_REGISTRY_OK)
        return ESP_ERR_INVALID_ARG;
    if (!make_manifest_cache((uint32_t)TECLA_GATEWAY_SQL_ID, snapshot,
            telemetry_manifest, local_nodes, &gateway_manifest_cache_staging))
        return ESP_ERR_INVALID_ARG;
    if (gateway_v3_mutex == NULL || xSemaphoreTake(gateway_v3_mutex, pdMS_TO_TICKS(250)) != pdTRUE)
        return ESP_ERR_TIMEOUT;
    const bool same_registry = gateway_registry_snapshot_found &&
        tecla_gateway_registry_equal(&gateway_registry_snapshot, snapshot);
    const bool same_mapping = gateway_telemetry_current_manifest_slot >= 0 &&
        map_hash_equal(&gateway_telemetry_manifest_history[
            gateway_telemetry_current_manifest_slot], telemetry_manifest);
    if (same_registry && same_mapping) {
        memcpy(gateway_manifest_local_nodes, local_nodes,
            sizeof(gateway_manifest_local_nodes));
        xSemaphoreGive(gateway_v3_mutex);
        actualizar_inventario_manifest_local(local_nodes, snapshot->node_count);
        /* Refreshing identical hashes must not rewrite flash every minute. */
        return actualizar_registro_pagina_local(TECLA_LOCAL_REGISTRY_API_CURRENT);
    }
    const int map_slot = select_manifest_history_slot(telemetry_manifest);
    if (map_slot < 0) {
        xSemaphoreGive(gateway_v3_mutex);
        ESP_LOGW(TAG, "No se reemplaza el manifiesto: hay tramas pendientes ligadas a revisiones anteriores");
        return ESP_ERR_NO_MEM;
    }

    for (uint8_t i = 0U; i < snapshot->node_count; ++i) {
        const esp_err_t peer_err = agregar_peer(snapshot->nodes[i].mac);
        if (peer_err != ESP_OK) {
            xSemaphoreGive(gateway_v3_mutex);
            return peer_err;
        }
    }
    const tecla_wire_v3_dispatch_status_t dispatch_status =
        tecla_wire_v3_gateway_dispatch_set_bindings(&gateway_v3_dispatch,
            snapshot->nodes, snapshot->node_count);
    if (dispatch_status != TECLA_WIRE_V3_DISPATCH_ACCEPTED) {
        xSemaphoreGive(gateway_v3_mutex);
        return ESP_ERR_INVALID_STATE;
    }

    esp_err_t err = tecla_gateway_manifest_cache_nvs_save(
        (uint32_t)TECLA_GATEWAY_SQL_ID, &gateway_manifest_cache_staging);
    if (err != ESP_OK) {
        const tecla_wire_v3_binding_t *old_nodes = gateway_registry_snapshot_found
            ? gateway_registry_snapshot.nodes : gateway_v3_bindings;
        const uint8_t old_count = gateway_registry_snapshot_found
            ? gateway_registry_snapshot.node_count
            : (uint8_t)TECLA_GATEWAY_V3_BINDING_COUNT;
        (void)tecla_wire_v3_gateway_dispatch_set_bindings(&gateway_v3_dispatch,
            old_count == 0U ? NULL : old_nodes, old_count);
        xSemaphoreGive(gateway_v3_mutex);
        ESP_LOGE(TAG, "No se aplicó el manifiesto: no se pudo guardar la copia local completa (%s)",
                 esp_err_to_name(err));
        return err;
    }
    const esp_err_t registry_err = tecla_gateway_registry_nvs_save(snapshot);
    if (registry_err != ESP_OK)
        ESP_LOGW(TAG, "La copia LKG completa quedó guardada; no se pudo refrescar el respaldo antiguo de MAC (%s)",
                 esp_err_to_name(registry_err));

    tecla_gateway_registry_snapshot_t previous = gateway_registry_snapshot;
    if (!gateway_registry_snapshot_found && !gateway_registry_snapshot_invalid &&
        TECLA_GATEWAY_V3_BINDING_COUNT <= TECLA_GATEWAY_REGISTRY_MAX_NODES) {
        previous.node_count = (uint8_t)TECLA_GATEWAY_V3_BINDING_COUNT;
        if (previous.node_count != 0U)
            memcpy(previous.nodes, gateway_v3_bindings,
                   (size_t)previous.node_count * sizeof(previous.nodes[0]));
    }
    gateway_registry_snapshot = *snapshot;
    gateway_registry_snapshot_found = true;
    gateway_registry_snapshot_invalid = false;
    gateway_manifest_cache_found = true;
    const bool revisions_changed = gateway_telemetry_current_manifest_slot < 0 ||
        !map_hash_equal(&gateway_telemetry_manifest_history[
            gateway_telemetry_current_manifest_slot], telemetry_manifest);
    gateway_telemetry_manifest_history[map_slot] = *telemetry_manifest;
    gateway_telemetry_current_manifest_slot = map_slot;
    memcpy(gateway_manifest_local_nodes, local_nodes,
        sizeof(gateway_manifest_local_nodes));
    xSemaphoreGive(gateway_v3_mutex);
    uint32_t ids[12] = {0U};
    const esp_err_t local_err = actualizar_registro_pagina_local(
        TECLA_LOCAL_REGISTRY_API_CURRENT);
    if (local_err != ESP_OK) ESP_LOGW(TAG, "No se actualizó registro de la página local (%s)", esp_err_to_name(local_err));
    actualizar_inventario_manifest_local(local_nodes, snapshot->node_count);

    if (revisions_changed) {
        /* Slot-to-sensor meaning can change with either manifest hash. Do not
         * display averages under a different mapping than the original samples. */
        tecla_gateway_local_server_clear_node_reports();
        if (rssi_mutex != NULL &&
            xSemaphoreTake(rssi_mutex, pdMS_TO_TICKS(250)) == pdTRUE) {
            tecla_gateway_reading_average_init(&gateway_average_cache);
            xSemaphoreGive(rssi_mutex);
        } else {
            ESP_LOGW(TAG, "No se pudo limpiar el promedio local tras cambiar el manifiesto");
        }
    }

    for (uint8_t i = 0U; i < previous.node_count; ++i) {
        const uint8_t *old_mac = previous.nodes[i].mac;
        if (snapshot_contiene_mac(snapshot, old_mac) ||
            (mac_configurada(node2_mac) && memcmp(old_mac, node2_mac, ESP_NOW_ETH_ALEN) == 0) ||
            (mac_configurada(node4_mac) && memcmp(old_mac, node4_mac, ESP_NOW_ETH_ALEN) == 0)) continue;
        if (esp_now_is_peer_exist(old_mac)) (void)esp_now_del_peer(old_mac);
    }
    ESP_LOGI(TAG, "Manifiesto aplicado: %u nodos vinculados; revisiones hash actualizadas",
             (unsigned)snapshot->node_count);
    return ESP_OK;
}

static esp_err_t sincronizar_manifest_api(void)
{
    if (TECLA_GATEWAY_SQL_ID == 0U || TECLA_GATEWAY_API_KEY[0] == '\0')
        return ESP_ERR_INVALID_STATE;
    char url[TECLA_GATEWAY_API_URL_CAPACITY];
    if (tecla_gateway_api_url_build(network_settings.api_base_url,
        "/gateway/v1/manifest", url, sizeof(url)) != TECLA_GATEWAY_URL_OK)
        return ESP_ERR_INVALID_ARG;

    gateway_manifest_http_body_t response = {0};
    response.body = calloc(1U, GATEWAY_MANIFEST_RESPONSE_CAPACITY);
    if (response.body == NULL) return ESP_ERR_NO_MEM;
    response.capacity = GATEWAY_MANIFEST_RESPONSE_CAPACITY;
    char gateway_id_header[16];
    (void)snprintf(gateway_id_header, sizeof(gateway_id_header), "%lu",
                   (unsigned long)TECLA_GATEWAY_SQL_ID);
    const esp_http_client_config_t config = {
        .url = url,
        .method = HTTP_METHOD_GET,
        .timeout_ms = HTTP_TIMEOUT_MS,
        .event_handler = recibir_manifest_http,
        .user_data = &response,
    };
    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (client == NULL) { free(response.body); return ESP_FAIL; }
    esp_http_client_set_header(client, "X-Gateway-Id", gateway_id_header);
    esp_http_client_set_header(client, "X-Gateway-Key", TECLA_GATEWAY_API_KEY);
    esp_err_t err = esp_http_client_perform(client);
    const int status = err == ESP_OK ? esp_http_client_get_status_code(client) : 0;
    if (err == ESP_OK && (status != 200 || response.overflow || response.length == 0U))
        err = response.overflow ? ESP_ERR_INVALID_SIZE : ESP_FAIL;
    tecla_gateway_registry_snapshot_t next = {0};
    if (err == ESP_OK && !manifest_to_registry(response.body, response.length,
            &next, &gateway_telemetry_manifest_staging,
            gateway_manifest_local_nodes_staging))
        err = ESP_ERR_INVALID_RESPONSE;
    if (err == ESP_OK) err = aplicar_manifest_runtime(&next,
        &gateway_telemetry_manifest_staging, gateway_manifest_local_nodes_staging);
    if (err != ESP_OK) ESP_LOGW(TAG, "Sincronización de manifiesto no aplicada (HTTP %d, %s); se conserva la última configuración válida",
                               status, esp_err_to_name(err));
    esp_http_client_cleanup(client);
    free(response.body);
    return err;
}

static void sincronizar_manifest_task(void *arg)
{
    (void)arg;
    for (;;) {
        if ((xEventGroupGetBits(wifi_events) & WIFI_CONNECTED_BIT) != 0U) {
            const esp_err_t err = sincronizar_manifest_api();
            if (err == ESP_ERR_INVALID_STATE &&
                (TECLA_GATEWAY_SQL_ID == 0U || TECLA_GATEWAY_API_KEY[0] == '\0')) {
                ESP_LOGW(TAG, "Manifiesto remoto desactivado: falta gateway SQL ID o clave local de API");
                vTaskDelay(pdMS_TO_TICKS(GATEWAY_MANIFEST_REFRESH_MS));
                continue;
            }
        }
        vTaskDelay(pdMS_TO_TICKS(GATEWAY_MANIFEST_REFRESH_MS));
    }
}

static char *crear_json_telemetria_v3(
    const tecla_gateway_telemetry_api_batch_t *batch)
{
    if (batch == NULL) return NULL;
    char *body = calloc(1U, GATEWAY_TELEMETRY_REQUEST_CAPACITY);
    if (body == NULL) return NULL;
    size_t body_length = 0U;
    if (!tecla_gateway_telemetry_build_json(batch, body,
            GATEWAY_TELEMETRY_REQUEST_CAPACITY, &body_length) || body_length == 0U) {
        free(body);
        return NULL;
    }
    return body;
}

static bool telemetry_api_parse_outcome(const cJSON *item,
    tecla_gateway_telemetry_item_outcome_t *outcome)
{
    uint32_t sensor_id = 0U;
    uint32_t tipo_dato_id = 0U;
    cJSON *status = cJSON_GetObjectItemCaseSensitive((cJSON *)item, "status");
    if (!cJSON_IsObject(item) || outcome == NULL ||
        !json_u32(cJSON_GetObjectItemCaseSensitive((cJSON *)item, "sensor_id"),
            false, &sensor_id) ||
        !json_u32(cJSON_GetObjectItemCaseSensitive((cJSON *)item, "tipo_dato_id"),
            false, &tipo_dato_id) || !cJSON_IsString(status) ||
        status->valuestring == NULL) return false;
    uint8_t item_status = 0U;
    if (strcmp(status->valuestring, "accepted") == 0)
        item_status = TECLA_GATEWAY_ITEM_ACCEPTED;
    else if (strcmp(status->valuestring, "duplicate") == 0)
        item_status = TECLA_GATEWAY_ITEM_DUPLICATE;
    else if (strcmp(status->valuestring, "rejected") == 0)
        item_status = TECLA_GATEWAY_ITEM_REJECTED;
    else return false;
    outcome->sensor_id = sensor_id;
    outcome->tipo_dato_id = tipo_dato_id;
    outcome->status = item_status;
    return true;
}

static bool telemetry_api_response_complete(
    const char *body, size_t body_length,
    const tecla_gateway_telemetry_api_batch_t *batch,
    tecla_gateway_telemetry_item_outcome_t outcomes[TECLA_GATEWAY_TELEMETRY_MAX_READINGS])
{
    if (body == NULL || body_length == 0U || batch == NULL || outcomes == NULL) return false;
    cJSON *root = cJSON_ParseWithLength(body, body_length);
    uint32_t schema_version = 0U;
    cJSON *accepted = cJSON_GetObjectItemCaseSensitive(root, "accepted");
    cJSON *items = cJSON_GetObjectItemCaseSensitive(root, "items");
    bool valid = cJSON_IsObject(root) && cJSON_IsTrue(accepted) &&
        json_u32(cJSON_GetObjectItemCaseSensitive(root, "schema_version"),
            false, &schema_version) && schema_version == 1U && cJSON_IsArray(items) &&
        cJSON_GetArraySize(items) == batch->reading_count;
    if (valid) {
        for (uint8_t i = 0U; i < batch->reading_count; ++i) {
            if (!telemetry_api_parse_outcome(cJSON_GetArrayItem(items, i), &outcomes[i])) {
                valid = false;
                break;
            }
        }
    }
    if (valid) valid = tecla_gateway_telemetry_outcomes_complete(
        batch, outcomes, batch->reading_count);
    cJSON_Delete(root);
    return valid;
}

static esp_err_t enviar_telemetria_v3_api(
    const tecla_gateway_telemetry_api_batch_t *batch)
{
    if (TECLA_GATEWAY_SQL_ID == 0U || TECLA_GATEWAY_API_KEY[0] == '\0' ||
        network_settings.api_base_url[0] == '\0') return ESP_ERR_INVALID_STATE;
    char url[TECLA_GATEWAY_API_URL_CAPACITY];
    if (tecla_gateway_api_url_build(network_settings.api_base_url, "/lecturas",
            url, sizeof(url)) != TECLA_GATEWAY_URL_OK) return ESP_ERR_INVALID_ARG;
    char *request_body = crear_json_telemetria_v3(batch);
    char *response_body = calloc(1U, GATEWAY_TELEMETRY_RESPONSE_CAPACITY);
    if (request_body == NULL || response_body == NULL) {
        free(request_body);
        free(response_body);
        return ESP_ERR_NO_MEM;
    }
    gateway_manifest_http_body_t response = {
        .body = response_body,
        .capacity = GATEWAY_TELEMETRY_RESPONSE_CAPACITY,
    };
    char gateway_id_header[16];
    (void)snprintf(gateway_id_header, sizeof(gateway_id_header), "%lu",
        (unsigned long)TECLA_GATEWAY_SQL_ID);
    const esp_http_client_config_t config = {
        .url = url,
        .method = HTTP_METHOD_POST,
        .timeout_ms = HTTP_TIMEOUT_MS,
        .event_handler = recibir_manifest_http,
        .user_data = &response,
    };
    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (client == NULL) {
        free(request_body);
        free(response_body);
        return ESP_FAIL;
    }
    esp_http_client_set_header(client, "Content-Type", "application/json");
    esp_http_client_set_header(client, "X-Gateway-Id", gateway_id_header);
    esp_http_client_set_header(client, "X-Gateway-Key", TECLA_GATEWAY_API_KEY);
    esp_http_client_set_post_field(client, request_body, (int)strlen(request_body));
    esp_err_t err = esp_http_client_perform(client);
    const int status = err == ESP_OK ? esp_http_client_get_status_code(client) : 0;
    tecla_gateway_telemetry_item_outcome_t outcomes[
        TECLA_GATEWAY_TELEMETRY_MAX_READINGS] = {0};
    if (err == ESP_OK && (status != 200 && status != 201)) err = ESP_FAIL;
    if (err == ESP_OK && (response.overflow ||
        !telemetry_api_response_complete(response.body, response.length,
            batch, outcomes))) err = ESP_ERR_INVALID_RESPONSE;
    if (err == ESP_OK) {
        for (uint8_t i = 0U; i < batch->reading_count; ++i) {
            if (outcomes[i].status == TECLA_GATEWAY_ITEM_REJECTED)
                ESP_LOGW(TAG, "API rechazó lectura de sensor %lu/tipo %lu; respuesta final guardada por API",
                    (unsigned long)outcomes[i].sensor_id,
                    (unsigned long)outcomes[i].tipo_dato_id);
        }
    } else {
        ESP_LOGW(TAG, "POST de telemetría v3 sin confirmación completa (HTTP %d, %s); se conserva la cabeza FIFO en RAM",
            status, esp_err_to_name(err));
    }
    esp_http_client_cleanup(client);
    free(request_body);
    free(response_body);
    return err;
}

static bool find_telemetry_manifest_locked(
    const tecla_wire_v3_telemetry_t *telemetry,
    tecla_gateway_telemetry_manifest_t *out)
{
    if (telemetry == NULL || out == NULL) return false;
    for (uint8_t i = 0U; i < GATEWAY_MANIFEST_HISTORY_SLOTS; ++i) {
        const tecla_gateway_telemetry_manifest_t *candidate =
            &gateway_telemetry_manifest_history[i];
        if (candidate->valid &&
            memcmp(candidate->manifest_revision, telemetry->manifest_revision, 32U) == 0 &&
            memcmp(candidate->assignment_revision, telemetry->assignment_revision, 32U) == 0) {
            *out = *candidate;
            return true;
        }
    }
    return false;
}

static void confirmar_head_telemetria_v3(
    const tecla_wire_v3_header_t *header)
{
    if (header == NULL || gateway_v3_mutex == NULL ||
        xSemaphoreTake(gateway_v3_mutex, pdMS_TO_TICKS(250)) != pdTRUE) return;
    const tecla_wire_v3_dispatch_status_t status =
        tecla_wire_v3_gateway_queue_ack_head(&gateway_v3_dispatch,
            header->firmware_node_id, header->boot_id, header->seq);
    xSemaphoreGive(gateway_v3_mutex);
    if (status != TECLA_WIRE_V3_DISPATCH_ACCEPTED &&
        status != TECLA_WIRE_V3_DISPATCH_QUEUE_EMPTY)
        ESP_LOGW(TAG, "No se liberó la lectura v3 de la cabeza de FIFO (%u)",
            (unsigned)status);
}

static void procesar_telemetria_v3_central(void *arg)
{
    (void)arg;
    tecla_wire_v3_buffered_telemetry_t head;
    tecla_gateway_telemetry_manifest_t manifest;
    tecla_gateway_telemetry_api_batch_t batch;
    for (;;) {
        if ((xEventGroupGetBits(wifi_events) & WIFI_CONNECTED_BIT) == 0U ||
            TECLA_GATEWAY_SQL_ID == 0U || TECLA_GATEWAY_API_KEY[0] == '\0' ||
            network_settings.api_base_url[0] == '\0') {
            vTaskDelay(pdMS_TO_TICKS(GATEWAY_TELEMETRY_RETRY_MS));
            continue;
        }
        tecla_wire_v3_dispatch_status_t queue_status = TECLA_WIRE_V3_DISPATCH_QUEUE_EMPTY;
        tecla_wire_v3_header_t header = {0};
        tecla_wire_v3_message_t message = {0};
        bool have_manifest = false;
        if (gateway_v3_mutex != NULL &&
            xSemaphoreTake(gateway_v3_mutex, pdMS_TO_TICKS(250)) == pdTRUE) {
            queue_status = tecla_wire_v3_gateway_queue_peek_head(
                &gateway_v3_dispatch, &head);
            if (queue_status == TECLA_WIRE_V3_DISPATCH_ACCEPTED &&
                tecla_wire_v3_decode_typed(head.frame, head.frame_len,
                    &header, &message) == TECLA_WIRE_V3_OK &&
                header.type == TECLA_WIRE_V3_TELEMETRY)
                have_manifest = find_telemetry_manifest_locked(
                    &message.telemetry, &manifest);
            xSemaphoreGive(gateway_v3_mutex);
        }
        if (queue_status == TECLA_WIRE_V3_DISPATCH_QUEUE_EMPTY) {
            vTaskDelay(pdMS_TO_TICKS(250));
            continue;
        }
        if (queue_status != TECLA_WIRE_V3_DISPATCH_ACCEPTED) {
            vTaskDelay(pdMS_TO_TICKS(GATEWAY_TELEMETRY_RETRY_MS));
            continue;
        }
        if (!have_manifest) {
            ESP_LOGW(TAG, "Telemetría nodo %lu seq %lu no tiene revisión de manifiesto en caché; se conserva local y no se remapea",
                (unsigned long)header.firmware_node_id, (unsigned long)header.seq);
            vTaskDelay(pdMS_TO_TICKS(GATEWAY_TELEMETRY_RETRY_MS));
            continue;
        }
        const tecla_gateway_telemetry_map_status_t mapped =
            tecla_gateway_telemetry_map_frame(&manifest, &header,
                &message.telemetry, &batch);
        if (mapped == TECLA_GATEWAY_TELEMETRY_MAP_LOCAL_ONLY ||
            mapped == TECLA_GATEWAY_TELEMETRY_MAP_NODE_NOT_OPERATIONAL) {
            ESP_LOGI(TAG, "Telemetría nodo %lu seq %lu queda solo local (%s; lecturas omitidas %u)",
                (unsigned long)header.firmware_node_id, (unsigned long)header.seq,
                tecla_gateway_telemetry_map_status_name(mapped),
                (unsigned)batch.skipped_local_count);
            confirmar_head_telemetria_v3(&header);
            continue;
        }
        if (mapped != TECLA_GATEWAY_TELEMETRY_MAP_OK) {
            ESP_LOGW(TAG, "Telemetría nodo %lu seq %lu no se envía (%s); cabeza retenida para evitar atribución incorrecta",
                (unsigned long)header.firmware_node_id, (unsigned long)header.seq,
                tecla_gateway_telemetry_map_status_name(mapped));
            vTaskDelay(pdMS_TO_TICKS(GATEWAY_TELEMETRY_RETRY_MS));
            continue;
        }
        const esp_err_t send_status = enviar_telemetria_v3_api(&batch);
        if (send_status == ESP_OK) {
            ESP_LOGI(TAG, "API resolvió %u lecturas crudas del nodo %lu seq %lu; se libera FIFO local",
                (unsigned)batch.reading_count, (unsigned long)header.firmware_node_id,
                (unsigned long)header.seq);
            confirmar_head_telemetria_v3(&header);
        } else {
            vTaskDelay(pdMS_TO_TICKS(GATEWAY_TELEMETRY_RETRY_MS));
        }
    }
}

static esp_err_t publicar_candidato_api(
    const tecla_gateway_discovery_candidate_t *candidate)
{
    if (candidate == NULL || TECLA_GATEWAY_SQL_ID == 0U ||
        TECLA_GATEWAY_API_KEY[0] == '\0' || network_settings.api_base_url[0] == '\0')
        return ESP_ERR_INVALID_STATE;

    char url[TECLA_GATEWAY_API_URL_CAPACITY];
    if (tecla_gateway_api_url_build(network_settings.api_base_url,
            "/gateway/v1/discovery/candidates", url, sizeof(url)) !=
        TECLA_GATEWAY_URL_OK) return ESP_ERR_INVALID_ARG;
    char body[TECLA_GATEWAY_DISCOVERY_JSON_CAPACITY];
    size_t body_length = 0U;
    if (tecla_gateway_discovery_candidate_json(candidate, body, sizeof(body),
            &body_length) != TECLA_GATEWAY_DISCOVERY_OK || body_length == 0U)
        return ESP_ERR_INVALID_RESPONSE;

    char gateway_id_header[16];
    (void)snprintf(gateway_id_header, sizeof(gateway_id_header), "%lu",
                   (unsigned long)TECLA_GATEWAY_SQL_ID);
    const esp_http_client_config_t config = {
        .url = url,
        .method = HTTP_METHOD_POST,
        .timeout_ms = HTTP_TIMEOUT_MS,
    };
    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (client == NULL) return ESP_FAIL;
    esp_http_client_set_header(client, "Content-Type", "application/json");
    esp_http_client_set_header(client, "X-Gateway-Id", gateway_id_header);
    esp_http_client_set_header(client, "X-Gateway-Key", TECLA_GATEWAY_API_KEY);
    esp_http_client_set_post_field(client, body, (int)body_length);
    esp_err_t err = esp_http_client_perform(client);
    const int status = err == ESP_OK ? esp_http_client_get_status_code(client) : 0;
    if (err == ESP_OK && status != 202)
        err = status >= 400 && status < 500 ? ESP_ERR_INVALID_RESPONSE : ESP_FAIL;
    esp_http_client_cleanup(client);
    return err;
}

static void reportar_candidatos_task(void *arg)
{
    (void)arg;
    tecla_gateway_discovery_candidate_t candidate;
    for (;;) {
        if (gateway_candidate_queue == NULL ||
            xQueueReceive(gateway_candidate_queue, &candidate, portMAX_DELAY) != pdTRUE)
            continue;
        if (TECLA_GATEWAY_SQL_ID == 0U || TECLA_GATEWAY_API_KEY[0] == '\0' ||
            network_settings.api_base_url[0] == '\0') {
            ESP_LOGW(TAG, "Candidato observado localmente; para publicarlo falta configurar gateway ID, clave individual y URL de API");
            continue;
        }
        if ((xEventGroupGetBits(wifi_events) & WIFI_CONNECTED_BIT) == 0U) {
            if (xQueueSendToBack(gateway_candidate_queue, &candidate, 0U) != pdTRUE)
                ESP_LOGW(TAG, "Candidato ID %lu descartado: cola llena mientras no hay Wi-Fi",
                         (unsigned long)candidate.firmware_node_id);
            vTaskDelay(pdMS_TO_TICKS(1000U));
            continue;
        }
        const esp_err_t err = publicar_candidato_api(&candidate);
        if (err == ESP_OK) {
            ESP_LOGI(TAG, "Candidato ID técnico %lu enviado a la API; no fue asignado automáticamente",
                     (unsigned long)candidate.firmware_node_id);
            continue;
        }
        if (err == ESP_ERR_INVALID_RESPONSE) {
            ESP_LOGE(TAG, "API rechazó definitivamente el candidato ID %lu; revisar ruta/contrato/auth",
                     (unsigned long)candidate.firmware_node_id);
            continue;
        }
        if (xQueueSendToBack(gateway_candidate_queue, &candidate, 0U) != pdTRUE)
            ESP_LOGW(TAG, "Candidato ID %lu descartado tras fallo (%s): cola llena",
                     (unsigned long)candidate.firmware_node_id, esp_err_to_name(err));
        else
            ESP_LOGW(TAG, "No se reportó candidato ID %lu (%s); se reintentará tras otros candidatos",
                     (unsigned long)candidate.firmware_node_id, esp_err_to_name(err));
        vTaskDelay(pdMS_TO_TICKS(GATEWAY_CANDIDATE_RETRY_MS));
    }
}
#endif

static esp_err_t iniciar_espnow(void)
{
    telemetry_queue = xQueueCreate(GATEWAY_QUEUE_LENGTH, sizeof(queued_telemetry_t));
    if (telemetry_queue == NULL) return ESP_ERR_NO_MEM;
    ESP_ERROR_CHECK(esp_now_init());
#if defined(CONFIG_TECLA_GATEWAY_WIRE_V3_RADIO) && CONFIG_TECLA_GATEWAY_WIRE_V3_RADIO
    gateway_v3_mutex = xSemaphoreCreateMutex();
    gateway_candidate_queue = xQueueCreate(GATEWAY_CANDIDATE_QUEUE_LENGTH,
                                            sizeof(tecla_gateway_discovery_candidate_t));
    const tecla_wire_v3_binding_t *initial_bindings = gateway_registry_snapshot_found
        ? gateway_registry_snapshot.nodes : (gateway_registry_snapshot_invalid ? NULL : gateway_v3_bindings);
    const uint8_t initial_binding_count = gateway_registry_snapshot_found
        ? gateway_registry_snapshot.node_count : (gateway_registry_snapshot_invalid ? 0U : (uint8_t)TECLA_GATEWAY_V3_BINDING_COUNT);
    const bool static_bindings_valid = gateway_registry_snapshot_found || gateway_registry_snapshot_invalid ||
        TECLA_GATEWAY_V3_BINDING_COUNT <= TECLA_WIRE_V3_MAX_BINDINGS;
    if (gateway_v3_mutex != NULL &&
        static_bindings_valid &&
        initial_binding_count <= TECLA_WIRE_V3_MAX_BINDINGS &&
        tecla_wire_v3_gateway_dispatch_init(&gateway_v3_dispatch,
            initial_binding_count == 0U ? NULL : initial_bindings,
            initial_binding_count) == TECLA_WIRE_V3_DISPATCH_ACCEPTED) {
        gateway_v3_rx_queue = xQueueCreate(GATEWAY_V3_RX_QUEUE_LENGTH,
                                            sizeof(gateway_v3_rx_item_t));
        bool peers_ready = gateway_v3_rx_queue != NULL;
        for (uint8_t i = 0U; peers_ready && i < initial_binding_count; ++i) {
            if (!mac_configurada(initial_bindings[i].mac)) {
                peers_ready = false;
                break;
            }
            const esp_err_t peer_err = agregar_peer(initial_bindings[i].mac);
            if (peer_err != ESP_OK) peers_ready = false;
        }
        if (peers_ready && xTaskCreate(procesar_v3_gateway, "gateway_v3_rx", 4096,
                                       NULL, 6, NULL) == pdPASS) {
            gateway_v3_ready = true;
            ESP_LOGI(TAG, "Receptor v3 activo: %u vínculos iniciales; se requiere manifiesto válido guardado o sincronizado para traducir telemetría",
                     (unsigned)initial_binding_count);
        } else {
            ESP_LOGE(TAG, "Receptor v3 no disponible; la ruta legacy permanece activa");
        }
    } else {
        ESP_LOGE(TAG, "Bindings v3 inválidos o sin recursos; se conserva ruta legacy");
    }
#endif
    ESP_ERROR_CHECK(esp_now_register_recv_cb(recibir_telemetria));
    ESP_ERROR_CHECK(agregar_peer(node2_mac));
    ESP_ERROR_CHECK(agregar_peer(node4_mac));
    if (!mac_configurada(node2_mac) || !mac_configurada(node4_mac)) {
        ESP_LOGW(TAG, "Falta configurar la MAC STA de uno o ambos nodos en gateway_config.local.h");
    }
    uint8_t mac_local[ESP_NOW_ETH_ALEN] = {0};
    ESP_ERROR_CHECK(esp_wifi_get_mac(WIFI_IF_STA, mac_local));
    ESP_LOGI(TAG, "MAC STA del gateway: " MACSTR, MAC2STR(mac_local));
    return ESP_OK;
}

static uint32_t tipo_dato_api(uint8_t tipo_valor)
{
    switch (tipo_valor) {
    case TECLA_TIPO_VALOR_TEMPERATURA: return TECLA_API_TIPO_TEMPERATURA;
    case TECLA_TIPO_VALOR_HUMEDAD: return TECLA_API_TIPO_HUMEDAD;
    case TECLA_TIPO_VALOR_VPD: return TECLA_API_TIPO_VPD;
    case TECLA_TIPO_VALOR_HUMEDAD_SUELO: return TECLA_API_TIPO_HUMEDAD_SUELO;
    case TECLA_TIPO_VALOR_CO2: return TECLA_API_TIPO_CO2;
    case TECLA_TIPO_VALOR_LUZ: return TECLA_API_TIPO_LUZ;
    default: return 0U;
    }
}

static esp_err_t enviar_backend(const tecla_telemetria_t *packet)
{
    char backend_url[TECLA_GATEWAY_API_URL_CAPACITY];
    const tecla_gateway_url_result_t url_result = tecla_gateway_api_url_build(
        network_settings.api_base_url, TECLA_GATEWAY_LEGACY_READINGS_PATH,
        backend_url, sizeof(backend_url));
    if (url_result != TECLA_GATEWAY_URL_OK) {
        return url_result == TECLA_GATEWAY_URL_DISABLED
            ? ESP_ERR_INVALID_STATE : ESP_ERR_INVALID_ARG;
    }

    cJSON *root = cJSON_CreateObject();
    cJSON *readings = cJSON_CreateArray();
    if (root == NULL || readings == NULL) {
        cJSON_Delete(root);
        cJSON_Delete(readings);
        return ESP_ERR_NO_MEM;
    }

    cJSON_AddNumberToObject(root, "dispositivo_id", packet->encabezado.id_nodo);
    cJSON_AddItemToObject(root, "lecturas", readings);
    for (uint8_t i = 0; i < packet->cantidad_lecturas; ++i) {
        const tecla_lectura_t *reading = &packet->lecturas[i];
        const uint32_t tipo_api = tipo_dato_api(reading->tipo_valor);
        if (reading->estado != TECLA_ESTADO_SENSOR_FUNCIONANDO ||
            !isfinite(reading->valor) || tipo_api == 0U) continue;
        cJSON *item = cJSON_CreateObject();
        if (item == NULL) {
            cJSON_Delete(root);
            return ESP_ERR_NO_MEM;
        }
        cJSON_AddNumberToObject(item, "tipo_dato_id", tipo_api);
        cJSON_AddNumberToObject(item, "dato", reading->valor);
        cJSON_AddItemToArray(readings, item);
    }
    if (cJSON_GetArraySize(readings) == 0) {
        cJSON_Delete(root);
        return ESP_ERR_INVALID_SIZE;
    }

    char *body = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    if (body == NULL) return ESP_ERR_NO_MEM;
    const esp_http_client_config_t config = {
        .url = backend_url,
        .method = HTTP_METHOD_POST,
        .timeout_ms = HTTP_TIMEOUT_MS,
    };
    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (client == NULL) {
        cJSON_free(body);
        return ESP_FAIL;
    }
    esp_http_client_set_header(client, "Content-Type", "application/json");
    esp_http_client_set_post_field(client, body, (int)strlen(body));
    esp_err_t err = esp_http_client_perform(client);
    if (err == ESP_OK) {
        const int status = esp_http_client_get_status_code(client);
        if (status < 200 || status >= 300) {
            ESP_LOGW(TAG, "Backend respondió HTTP %d", status);
            err = ESP_FAIL;
        }
    }
    esp_http_client_cleanup(client);
    cJSON_free(body);
    return err;
}

static esp_err_t enviar_ack(const queued_telemetry_t *queued, bool aceptado)
{
    tecla_confirmacion_t ack = {0};
    ack.encabezado.version_protocolo = TECLA_VERSION_PROTOCOLO;
    ack.encabezado.tipo = TECLA_TRAMA_CONFIRMACION;
    ack.encabezado.tamano_carga = (uint16_t)(sizeof(ack) - sizeof(ack.encabezado));
    ack.encabezado.secuencia = queued->telemetry.encabezado.secuencia;
    ack.encabezado.id_nodo = queued->telemetry.encabezado.id_nodo;
    ack.secuencia_confirmada = queued->telemetry.encabezado.secuencia;
    ack.aceptado = aceptado ? 1U : 0U;
    return esp_now_send(queued->source_mac, (const uint8_t *)&ack, sizeof(ack));
}

static void registrar_reporte_local_v2(const queued_telemetry_t *queued)
{
    if (queued == NULL) return;
    const tecla_telemetria_t *packet = &queued->telemetry;
    tecla_gateway_local_node_report_t report = {0};
    report.firmware_node_id = packet->encabezado.id_nodo;
    report.protocol_version = packet->encabezado.version_protocolo;
    report.node_health = packet->estado_nodo;
    report.battery_percent = packet->bateria_porcentaje;
    report.sample_interval_s = packet->intervalo_lectura_s;
    report.sequence = packet->encabezado.secuencia;
    report.received_monotonic_us = queued->captured_monotonic_us;
    for (uint8_t i = 0U; i < packet->cantidad_lecturas &&
         report.reading_count < TECLA_LOCAL_SERVER_MAX_READINGS; ++i) {
        const tecla_lectura_t *source = &packet->lecturas[i];
        if (!isfinite(source->valor) || source->id_sensor == 0U ||
            source->tipo_valor == 0U || source->tipo_valor > 7U ||
            source->estado == 0U || source->estado > 5U) continue;
        tecla_gateway_local_reading_t *target =
            &report.readings[report.reading_count++];
        target->slot_code = source->id_sensor;
        target->measurement_code = source->tipo_valor;
        target->sensor_health = source->estado;
        target->value = source->valor;
    }
    const esp_err_t err = tecla_gateway_local_server_record_node_report(&report);
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE && err != ESP_ERR_NOT_FOUND)
        ESP_LOGW(TAG, "No se guardó el estado local v2 del nodo %lu (%s)",
                 (unsigned long)report.firmware_node_id, esp_err_to_name(err));
}

static void procesar_cola(void *arg)
{
    (void)arg;
    queued_telemetry_t queued;
    for (;;) {
        if (xQueueReceive(telemetry_queue, &queued, portMAX_DELAY) != pdTRUE) continue;
        const uint32_t id = queued.telemetry.encabezado.id_nodo;
        const uint32_t sequence = queued.telemetry.encabezado.secuencia;
        tecla_rssi_snapshot_t rssi = {0};
        if (xSemaphoreTake(rssi_mutex, portMAX_DELAY) == pdTRUE) {
            (void)tecla_rssi_monitor_record(&rssi_monitor, id, queued.rssi_dbm,
                                            queued.captured_monotonic_us);
            const bool have_rssi = tecla_rssi_monitor_snapshot(&rssi_monitor, id,
                (uint64_t)esp_timer_get_time(), UINT64_C(60000000), &rssi);
            xSemaphoreGive(rssi_mutex);
            if (have_rssi) {
                ESP_LOGI(TAG, "RSSI recibido por gateway nodo %lu: último %d dBm, ventana %u (min %d/prom %.1f/máx %d), edad %llu ms%s",
                         (unsigned long)id, (int)rssi.last_dbm,
                         (unsigned)rssi.sample_count, (int)rssi.min_dbm,
                         (double)rssi.average_dbm, (int)rssi.max_dbm,
                         (unsigned long long)(rssi.age_us / 1000U),
                         rssi.stale ? " obsoleto" : "");
            }
        }
        if (id < 5U && sequence_valid[id] && last_sequence[id] == sequence) {
            ESP_LOGI(TAG, "Secuencia repetida %lu del nodo %lu; ACK sin volver a insertar",
                     (unsigned long)sequence, (unsigned long)id);
            (void)enviar_ack(&queued, true);
            continue;
        }
        registrar_reporte_local_v2(&queued);

        esp_err_t result = ESP_FAIL;
        for (unsigned attempt = 1; attempt <= 3U; ++attempt) {
            if ((xEventGroupGetBits(wifi_events) & WIFI_CONNECTED_BIT) != 0U) {
                result = enviar_backend(&queued.telemetry);
                if (result == ESP_OK) break;
            } else {
                result = ESP_ERR_INVALID_STATE;
            }
            ESP_LOGW(TAG, "POST fallido para nodo %lu, secuencia %lu (intento %u/3)",
                     (unsigned long)id, (unsigned long)sequence, attempt);
            vTaskDelay(pdMS_TO_TICKS(WIFI_RETRY_DELAY_MS));
        }
        const bool accepted = result == ESP_OK;
        if (accepted && id < 5U) {
            last_sequence[id] = sequence;
            sequence_valid[id] = true;
        }
        const esp_err_t ack_err = enviar_ack(&queued, accepted);
        ESP_LOGI(TAG, "Nodo %lu seq %lu: backend %s; ACK %s",
                 (unsigned long)id, (unsigned long)sequence,
                 accepted ? "aceptó" : "falló", esp_err_to_name(ack_err));
    }
}

void app_main(void)
{
    tecla_rssi_monitor_init(&rssi_monitor);
#if defined(CONFIG_TECLA_GATEWAY_WIRE_V3_RADIO) && CONFIG_TECLA_GATEWAY_WIRE_V3_RADIO
    tecla_gateway_reading_average_init(&gateway_average_cache);
#endif
    rssi_mutex = xSemaphoreCreateMutex();
    ESP_ERROR_CHECK(rssi_mutex == NULL ? ESP_ERR_NO_MEM : ESP_OK);
    esp_err_t nvs_resultado = nvs_flash_init();
    if (nvs_resultado == ESP_ERR_NVS_NO_FREE_PAGES || nvs_resultado == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_LOGE(TAG, "NVS requiere recuperación (%s); no se borrará porque puede contener órdenes pendientes",
                 esp_err_to_name(nvs_resultado));
        ESP_ERROR_CHECK(nvs_resultado);
    }
    ESP_ERROR_CHECK(nvs_resultado);
    tecla_gateway_network_settings_t settings_defaults;
    tecla_gateway_network_settings_defaults(&settings_defaults,
        TECLA_GATEWAY_WIFI_SSID, TECLA_GATEWAY_WIFI_PASSWORD,
        TECLA_GATEWAY_API_BASE_URL);
    bool settings_loaded = false;
    const esp_err_t settings_result = tecla_gateway_network_settings_load(
        &network_settings, &settings_defaults, &settings_loaded);
    if (settings_result != ESP_OK) {
        ESP_LOGE(TAG, "Configuración Wi-Fi/API persistida inválida (%s); se usan valores de compilación sin borrar NVS",
                 esp_err_to_name(settings_result));
        network_settings = settings_defaults;
    } else {
        ESP_LOGI(TAG, "Configuración Wi-Fi/API cargada desde %s",
                 settings_loaded ? "NVS" : "valores iniciales de compilación");
    }
#if defined(CONFIG_TECLA_GATEWAY_WIRE_V3_RADIO) && CONFIG_TECLA_GATEWAY_WIRE_V3_RADIO
    if (TECLA_GATEWAY_SQL_ID == 0U) {
        gateway_registry_snapshot_invalid = true;
        gateway_registry_snapshot_found = false;
        ESP_LOGE(TAG, "No se cargan asignaciones v3 sin un ID SQL de gateway configurado");
    } else {
        bool cache_entry_found = false;
        const esp_err_t cache_load = tecla_gateway_manifest_cache_nvs_load(
            (uint32_t)TECLA_GATEWAY_SQL_ID, &gateway_manifest_cache_staging,
            &cache_entry_found);
        if (cache_load == ESP_OK && cache_entry_found) {
            gateway_registry_snapshot = gateway_manifest_cache_staging.registry;
            gateway_registry_snapshot_found = true;
            gateway_registry_snapshot_invalid = false;
            gateway_manifest_cache_found = true;
            gateway_telemetry_manifest_history[0] = gateway_manifest_cache_staging.telemetry;
            gateway_telemetry_current_manifest_slot = 0;
            if (!manifest_cache_to_local_nodes(&gateway_manifest_cache_staging,
                    gateway_manifest_local_nodes)) {
                gateway_registry_snapshot_found = false;
                gateway_registry_snapshot_invalid = true;
                gateway_manifest_cache_found = false;
                gateway_telemetry_current_manifest_slot = -1;
                memset(gateway_telemetry_manifest_history, 0,
                       sizeof(gateway_telemetry_manifest_history));
                ESP_LOGE(TAG, "Copia LKG no se pudo reconstruir; el gateway no usará asignaciones locales");
            } else {
                ESP_LOGI(TAG, "Manifiesto LKG completo recuperado para gateway %lu: %u nodos; se usa hasta validar uno nuevo desde API",
                    (unsigned long)gateway_manifest_cache_staging.gateway_id,
                    (unsigned)gateway_registry_snapshot.node_count);
            }
        } else if (cache_load != ESP_OK) {
            gateway_registry_snapshot_invalid = true;
            gateway_registry_snapshot_found = false;
            ESP_LOGE(TAG, "Copia LKG inválida o inaccesible (%s); no se usará el registro antiguo ni se abrirá la allowlist radio",
                     esp_err_to_name(cache_load));
        } else {
            /* Migrate the pre-cache ID/MAC snapshot for discovery only. It has no
             * sensor mapping, so v3 measurements remain disabled until API sync. */
            const esp_err_t registry_load = tecla_gateway_registry_nvs_load(
                &gateway_registry_snapshot, &gateway_registry_snapshot_found);
            if (registry_load != ESP_OK) {
                gateway_registry_snapshot_invalid = true;
                gateway_registry_snapshot_found = false;
                ESP_LOGE(TAG, "Registro anterior de asignaciones inválido (%s); no se borra NVS",
                         esp_err_to_name(registry_load));
            } else if (gateway_registry_snapshot_found) {
                ESP_LOGW(TAG, "Se recuperó el registro antiguo de ID/MAC (%u nodos), sin mapeo de sensores; sincronice API antes de procesar telemetría",
                         (unsigned)gateway_registry_snapshot.node_count);
            }
        }
    }
#endif
    uint8_t comandos_pendientes = 0U;
    uint8_t comandos_recuperados = 0U;
    const esp_err_t command_queue_result =
        tecla_gateway_command_queue_init(&comandos_pendientes, &comandos_recuperados);
    if (command_queue_result == ESP_OK) {
        ESP_LOGI(TAG, "Cola durable de órdenes: %u pendientes; %u en vuelo recuperadas para reintento",
                 (unsigned)comandos_pendientes, (unsigned)comandos_recuperados);
    } else {
        ESP_LOGE(TAG, "Cola de órdenes no disponible (%s); se conserva NVS y el gateway seguirá solo con telemetría",
                 esp_err_to_name(command_queue_result));
    }
    ESP_ERROR_CHECK(iniciar_wifi());
    ESP_ERROR_CHECK(iniciar_espnow());
    ESP_ERROR_CHECK(xTaskCreate(procesar_cola, "procesar_telemetria", 8192,
                                NULL, 5, NULL) == pdPASS ? ESP_OK : ESP_ERR_NO_MEM);
#if defined(CONFIG_TECLA_GATEWAY_WIRE_V3_RADIO) && CONFIG_TECLA_GATEWAY_WIRE_V3_RADIO
    if (gateway_v3_ready) {
        if (gateway_candidate_queue != NULL) {
            ESP_ERROR_CHECK(xTaskCreate(reportar_candidatos_task, "candidate_report", 4096,
                                        NULL, 3, NULL) == pdPASS ? ESP_OK : ESP_ERR_NO_MEM);
        } else {
            ESP_LOGE(TAG, "Sin memoria para la cola de candidatos; los nodos no vinculados no aparecerán en la plataforma");
        }
        ESP_ERROR_CHECK(xTaskCreate(sincronizar_manifest_task, "gateway_manifest", 6144,
                                    NULL, 4, NULL) == pdPASS ? ESP_OK : ESP_ERR_NO_MEM);
        ESP_ERROR_CHECK(xTaskCreate(procesar_telemetria_v3_central,
                                    "gateway_v3_http", 8192,
                                    NULL, 3, NULL) == pdPASS ? ESP_OK : ESP_ERR_NO_MEM);
    }
#endif
    ESP_LOGI(TAG, "Gateway listo; envío central %s",
             network_settings.api_base_url[0] == '\0' ? "deshabilitado (sin URL de API)" : "configurado");
}
