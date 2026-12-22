#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "cJSON.h"
#include "esp_attr.h"
#include "esp_crt_bundle.h"
#include "esp_event.h"
#include "esp_heap_caps.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_netif.h"
#include "esp_netif_sntp.h"
#include "esp_now.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "freertos/idf_additions.h"
#include "nvs_flash.h"
#include "sdkconfig.h"

#include "tecla_protocol.h"
#include "envio_espnow_gateway.h"
#include "cola_comandos.h"
#include "monitor_rssi.h"
#include "indicador_estado.h"
#include "servidor_local.h"
#include "url_api_gateway.h"
#include "configuracion_red_gateway.h"
#include "politica_reintento_wifi.h"
#include "promedio_lecturas.h"
#include "cache_telemetria.h"
#include "battery_cadence.h"
#include "punto_acceso_gateway.h"
#include "driver/gpio.h"
#if defined(CONFIG_TECLA_GATEWAY_ESPNOW_NODES_ENABLE) && CONFIG_TECLA_GATEWAY_ESPNOW_NODES_ENABLE
#include "candidato_descubrimiento.h"
#include "puente_ordenes_radio.h"
#include "tecla_wire_v3.h"
#include "gateway_dispatch.h"
#include "registro_gateway.h"
#include "registro_gateway_nvs.h"
#include "cache_manifiesto_gateway.h"
#include "cache_manifiesto_gateway_nvs.h"
#include "puente_telemetria.h"
#include "constructor_configuracion_manifiesto.h"
#include "manifiesto_prueba_local.h"
#endif

#if __has_include("gateway_config.local.h")
#include "gateway_config.local.h"
#else
#include "configuracion_gateway.ejemplo.h"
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
#ifndef TECLA_GATEWAY_ESPNOW_FALLBACK_CHANNEL
#if defined(CONFIG_TECLA_GATEWAY_ESPNOW_FALLBACK_CHANNEL)
#define TECLA_GATEWAY_ESPNOW_FALLBACK_CHANNEL CONFIG_TECLA_GATEWAY_ESPNOW_FALLBACK_CHANNEL
#elif defined(TECLA_GATEWAY_ESPNOW_CHANNEL)
// Compatibilidad con compilaciones antiguas sin esta opción de Kconfig.
#define TECLA_GATEWAY_ESPNOW_FALLBACK_CHANNEL TECLA_GATEWAY_ESPNOW_CHANNEL
#else
#define TECLA_GATEWAY_ESPNOW_FALLBACK_CHANNEL 1U
#endif
#endif

// menuconfig prevalece sobre un canal guardado en un header local antiguo.
#if defined(CONFIG_TECLA_GATEWAY_ESPNOW_FALLBACK_CHANNEL)
#undef TECLA_GATEWAY_ESPNOW_FALLBACK_CHANNEL
#define TECLA_GATEWAY_ESPNOW_FALLBACK_CHANNEL CONFIG_TECLA_GATEWAY_ESPNOW_FALLBACK_CHANNEL
#endif

#define TECLA_GATEWAY_LEGACY_READINGS_PATH "/lecturas"
#define TECLA_GATEWAY_API_URL_CAPACITY 256U

#define WIFI_CONNECTED_BIT BIT0
#define WIFI_RETRY_REQUEST_BIT BIT1
#define WIFI_LINK_EVENT_BITS WIFI_CONNECTED_BIT
#define GATEWAY_TIME_SYNCED_BIT BIT0
#define GATEWAY_TIME_MIN_UNIX ((time_t)1735689600)
#define GATEWAY_TIME_SYNC_WAIT_MS 20000U
#ifndef WIFI_CONNECT_TIMEOUT_MS
#if defined(CONFIG_TECLA_GATEWAY_WIFI_INITIAL_CONNECT_TIMEOUT_MS)
#define WIFI_CONNECT_TIMEOUT_MS CONFIG_TECLA_GATEWAY_WIFI_INITIAL_CONNECT_TIMEOUT_MS
#else
#define WIFI_CONNECT_TIMEOUT_MS 60000U
#endif
#endif
#ifndef WIFI_RECONNECT_TIMEOUT_MS
#if defined(CONFIG_TECLA_GATEWAY_WIFI_RECONNECT_TIMEOUT_MS)
#define WIFI_RECONNECT_TIMEOUT_MS CONFIG_TECLA_GATEWAY_WIFI_RECONNECT_TIMEOUT_MS
#else
#define WIFI_RECONNECT_TIMEOUT_MS 15000U
#endif
#endif
#define GATEWAY_QUEUE_LENGTH 8U
#define GATEWAY_V3_RX_QUEUE_LENGTH 32U
#define GATEWAY_CANDIDATE_QUEUE_LENGTH 8U
#define GATEWAY_CANDIDATE_PENDING_CAPACITY (GATEWAY_CANDIDATE_QUEUE_LENGTH + 1U)
#define GATEWAY_MANIFEST_RESPONSE_CAPACITY 24576U
#define GATEWAY_MANIFEST_RETRY_MS 15000U
#define GATEWAY_MANIFEST_REFRESH_MS 60000U
#define GATEWAY_CANDIDATE_RETRY_MS 30000U
#define GATEWAY_PRESENCE_HEARTBEAT_MS 60000U
#define GATEWAY_PRESENCE_RETRY_MS 5000U
#define GATEWAY_TELEMETRY_RETRY_MS 5000U
#define GATEWAY_TELEMETRY_REQUEST_CAPACITY 4096U
#define GATEWAY_TELEMETRY_RESPONSE_CAPACITY 8192U
#define GATEWAY_COMMAND_RESPONSE_CAPACITY 4096U
#define GATEWAY_COMMAND_WAKE_QUEUE_LENGTH 8U
#define GATEWAY_COMMAND_POLL_MS 15000U
#define GATEWAY_COMMAND_REPORT_RETRY_MS 5000U
#define GATEWAY_COMMAND_HTTP_TIMEOUT_MS 1200
#define GATEWAY_COMMAND_WAKE_BUDGET_MS 9000U
#define GATEWAY_MANIFEST_HISTORY_SLOTS 3U
#define HTTP_TIMEOUT_MS 5000
#define WIFI_RETRY_DELAY_MS 500U
#define GATEWAY_LOCAL_DIAGNOSTIC_RETENTION_US UINT64_C(18000000000)

#ifndef TECLA_GATEWAY_LOCAL_AP_SSID
#define TECLA_GATEWAY_LOCAL_AP_SSID "TECLA-Gateway"
#endif
#ifndef TECLA_GATEWAY_LOCAL_AP_PASSWORD
#define TECLA_GATEWAY_LOCAL_AP_PASSWORD "CAMBIAR_CLAVE_AP_123"
#endif
#ifndef TECLA_GATEWAY_LOCAL_AP_MAX_CONNECTIONS
#if defined(CONFIG_TECLA_GATEWAY_LOCAL_AP_MAX_CONNECTIONS)
#define TECLA_GATEWAY_LOCAL_AP_MAX_CONNECTIONS CONFIG_TECLA_GATEWAY_LOCAL_AP_MAX_CONNECTIONS
#else
#define TECLA_GATEWAY_LOCAL_AP_MAX_CONNECTIONS 4U
#endif
#endif
// menuconfig prevalece sobre valores no secretos de un header local antiguo.
#if defined(CONFIG_TECLA_GATEWAY_LOCAL_AP_SSID)
#undef TECLA_GATEWAY_LOCAL_AP_SSID
#define TECLA_GATEWAY_LOCAL_AP_SSID CONFIG_TECLA_GATEWAY_LOCAL_AP_SSID
#endif
#if defined(CONFIG_TECLA_GATEWAY_LOCAL_AP_MAX_CONNECTIONS)
#undef TECLA_GATEWAY_LOCAL_AP_MAX_CONNECTIONS
#define TECLA_GATEWAY_LOCAL_AP_MAX_CONNECTIONS \
    CONFIG_TECLA_GATEWAY_LOCAL_AP_MAX_CONNECTIONS
#endif

static const char *TAG = "gateway";
static EventGroupHandle_t wifi_events;
static EventGroupHandle_t gateway_time_sync_events;
static bool gateway_time_sync_started;
static TickType_t gateway_time_warning_tick;
static SemaphoreHandle_t gateway_https_mutex;
static QueueHandle_t telemetry_queue;
static tecla_rssi_monitor_t rssi_monitor;
// Protege los diagnósticos, el RSSI y el promedio local en RAM.
static SemaphoreHandle_t gateway_diagnostics_mutex;
static tecla_gateway_telemetry_cache_t gateway_local_telemetry_cache;
#if defined(CONFIG_TECLA_GATEWAY_ESPNOW_NODES_ENABLE) && CONFIG_TECLA_GATEWAY_ESPNOW_NODES_ENABLE
static tecla_gateway_reading_average_cache_t gateway_average_cache EXT_RAM_BSS_ATTR;
#endif
static bool local_ap_only_mode;
static bool sta_credentials_configured;
// Durante el arranque se reintenta la conexión al router de inmediato unas
// cuantas veces: un hotspot de teléfono o un router que tarda en anunciarse
// suele fallar en el primer intento.
#define WIFI_INITIAL_QUICK_RETRIES 8U
static bool gateway_ap_is_custom;
static char gateway_ap_ssid[TECLA_GATEWAY_AP_SSID_CAPACITY];

// Recuperación del punto de acceso: con el gateway encendido, mantener
// presionado BOOT (GPIO28 en ESP32-C5) 5 s borra el SSID/contraseña guardados y
// reinicia con los valores por defecto. No se usa al encender porque BOOT
// presionado en el arranque entra al modo de descarga.
#define GATEWAY_AP_RESET_GPIO GPIO_NUM_28
#define GATEWAY_AP_RESET_HOLD_MS 5000U

static void gateway_ap_reset_button_task(void *arg)
{
    (void)arg;
    const gpio_config_t button = {
        .pin_bit_mask = 1ULL << GATEWAY_AP_RESET_GPIO,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    if (gpio_config(&button) != ESP_OK) {
        vTaskDelete(NULL);
        return;
    }
    uint32_t held_ms = 0U;
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(100));
        if (gpio_get_level(GATEWAY_AP_RESET_GPIO) != 0) {
            held_ms = 0U;
            continue;
        }
        held_ms += 100U;
        if (held_ms == 1000U)
            ESP_LOGW(TAG, "BOOT presionado; manténgalo 5 s para restablecer el punto de acceso");
        if (held_ms >= GATEWAY_AP_RESET_HOLD_MS) {
            const esp_err_t err = tecla_gateway_ap_settings_erase();
            ESP_LOGW(TAG, "Punto de acceso restablecido a valores por defecto (%s); reiniciando",
                     esp_err_to_name(err));
            vTaskDelay(pdMS_TO_TICKS(300));
            esp_restart();
        }
    }
}
static volatile bool wifi_initial_phase;
static volatile uint8_t wifi_initial_retries;
static wifi_config_t gateway_ap_config;
static tecla_gateway_network_settings_t network_settings;
static uint32_t last_sequence[5];
static bool sequence_valid[5];
static bool gateway_command_storage_ready;

static void gateway_sntp_time_synced(struct timeval *tv)
{
    (void)tv;
    if (gateway_time_sync_events != NULL)
        xEventGroupSetBits(gateway_time_sync_events, GATEWAY_TIME_SYNCED_BIT);
}

static esp_err_t gateway_start_time_sync(void)
{
    if (gateway_time_sync_started) return ESP_OK;
    gateway_time_sync_events = xEventGroupCreate();
    if (gateway_time_sync_events == NULL) return ESP_ERR_NO_MEM;

    esp_sntp_config_t config = ESP_NETIF_SNTP_DEFAULT_CONFIG("pool.ntp.org");
    config.sync_cb = gateway_sntp_time_synced;
    const esp_err_t err = esp_netif_sntp_init(&config);
    if (err != ESP_OK) {
        vEventGroupDelete(gateway_time_sync_events);
        gateway_time_sync_events = NULL;
        return err;
    }
    gateway_time_sync_started = true;
    ESP_LOGI(TAG, "Sincronización de hora SNTP iniciada para validar HTTPS");
    return ESP_OK;
}

static bool gateway_wait_for_valid_time(void)
{
    if (time(NULL) >= GATEWAY_TIME_MIN_UNIX) return true;
    if (!gateway_time_sync_started || gateway_time_sync_events == NULL) return false;

    const EventBits_t bits = xEventGroupWaitBits(gateway_time_sync_events,
        GATEWAY_TIME_SYNCED_BIT, pdFALSE, pdTRUE,
        pdMS_TO_TICKS(GATEWAY_TIME_SYNC_WAIT_MS));
    return (bits & GATEWAY_TIME_SYNCED_BIT) != 0U &&
        time(NULL) >= GATEWAY_TIME_MIN_UNIX;
}

static esp_http_client_handle_t gateway_http_client_init(
    esp_http_client_config_t *config)
{
    if (config == NULL) return NULL;
    if (!gateway_wait_for_valid_time()) {
        const TickType_t now = xTaskGetTickCount();
        if (gateway_time_warning_tick == 0U ||
            now - gateway_time_warning_tick >= pdMS_TO_TICKS(30000U)) {
            ESP_LOGW(TAG, "Solicitud HTTPS aplazada: el reloj aún no se sincroniza por SNTP");
            gateway_time_warning_tick = now;
        }
        return NULL;
    }
    if (gateway_https_mutex == NULL ||
        xSemaphoreTake(gateway_https_mutex, pdMS_TO_TICKS(15000U)) != pdTRUE)
        return NULL;
    config->crt_bundle_attach = esp_crt_bundle_attach;
    esp_http_client_handle_t client = esp_http_client_init(config);
    if (client == NULL) xSemaphoreGive(gateway_https_mutex);
    return client;
}

static void gateway_http_client_cleanup(esp_http_client_handle_t client)
{
    if (client == NULL) return;
    esp_http_client_cleanup(client);
    if (gateway_https_mutex != NULL) xSemaphoreGive(gateway_https_mutex);
}

// El LED muestra actividad; no confirma que el servidor aceptó una lectura.
static esp_err_t gateway_http_perform(esp_http_client_handle_t client,
                                      int *http_status_out)
{
    if (client == NULL) return ESP_ERR_INVALID_ARG;
    tecla_gateway_status_led_show_activity(
        TECLA_GATEWAY_LED_ACTIVITY_HTTP_REQUEST);
    const esp_err_t err = esp_http_client_perform(client);
    const int status = err == ESP_OK
        ? esp_http_client_get_status_code(client) : 0;
    if (http_status_out != NULL) *http_status_out = status;

    if (!sta_credentials_configured) {
        tecla_gateway_status_led_set_state(TECLA_GATEWAY_LED_LOCAL_ONLY);
    } else if (wifi_events != NULL &&
               (xEventGroupGetBits(wifi_events) & WIFI_CONNECTED_BIT) == 0U) {
        tecla_gateway_status_led_set_state(TECLA_GATEWAY_LED_WIFI_OFFLINE);
    } else if (err != ESP_OK || status <= 0 || status >= 500) {
        tecla_gateway_status_led_set_state(TECLA_GATEWAY_LED_API_UNAVAILABLE);
    } else if (status >= 200 && status < 300) {
        tecla_gateway_status_led_set_state(TECLA_GATEWAY_LED_API_READY);
    } else {
        tecla_gateway_status_led_set_state(TECLA_GATEWAY_LED_API_REJECTED);
    }
    return err;
}

#if defined(CONFIG_TECLA_GATEWAY_ESPNOW_NODES_ENABLE) && CONFIG_TECLA_GATEWAY_ESPNOW_NODES_ENABLE
typedef struct {
    uint8_t source_mac[ESP_NOW_ETH_ALEN];
    int8_t rssi_dbm;
    uint64_t captured_monotonic_us;
    uint16_t frame_len;
    uint8_t frame[TECLA_WIRE_V3_MAX_FRAME_SIZE];
} gateway_v3_rx_item_t;

static const tecla_wire_v3_binding_t gateway_v3_bindings[] =
    TECLA_GATEWAY_V3_BINDINGS_INITIALIZER;
static tecla_wire_v3_gateway_dispatch_t gateway_v3_dispatch EXT_RAM_BSS_ATTR;
static QueueHandle_t gateway_v3_rx_queue;
static QueueHandle_t gateway_candidate_queue;
typedef struct {
    bool valid;
    uint32_t firmware_node_id;
    uint8_t mac[ESP_NOW_ETH_ALEN];
} gateway_candidate_pending_key_t;
static gateway_candidate_pending_key_t gateway_candidate_pending_keys[
    GATEWAY_CANDIDATE_PENDING_CAPACITY];
static QueueHandle_t gateway_command_wake_queue;
static SemaphoreHandle_t gateway_v3_mutex;
static SemaphoreHandle_t gateway_presence_mutex;
static bool gateway_v3_ready;
static uint32_t gateway_v3_rx_dropped_total;
static TaskHandle_t gateway_command_worker_task;
static TickType_t gateway_command_last_poll_tick;
static tecla_gateway_registry_snapshot_t gateway_registry_snapshot;
static bool gateway_registry_snapshot_found;
static bool gateway_registry_snapshot_invalid;
static bool gateway_manifest_cache_found;
static tecla_gateway_local_manifest_node_t gateway_manifest_local_nodes[TECLA_GATEWAY_REGISTRY_MAX_NODES] EXT_RAM_BSS_ATTR;
static tecla_gateway_local_manifest_node_t gateway_manifest_local_nodes_staging[TECLA_GATEWAY_REGISTRY_MAX_NODES] EXT_RAM_BSS_ATTR;
static tecla_gateway_telemetry_manifest_t gateway_telemetry_manifest_history[GATEWAY_MANIFEST_HISTORY_SLOTS] EXT_RAM_BSS_ATTR;
static tecla_gateway_telemetry_manifest_t gateway_telemetry_manifest_staging EXT_RAM_BSS_ATTR;
static tecla_gateway_manifest_cache_t gateway_manifest_cache_staging EXT_RAM_BSS_ATTR;
static int gateway_telemetry_current_manifest_slot = -1;
static tecla_wire_v3_led_policy_t led_staging[TECLA_GATEWAY_REGISTRY_MAX_NODES];
static int64_t led_manifest_received_us;

/* Called with gateway_v3_mutex held before responding to a heartbeat. */
static void led_expire_if_needed(void)
{
    if (led_manifest_received_us != 0 &&
        esp_timer_get_time() - led_manifest_received_us > INT64_C(180000000)) {
        memset(gateway_v3_dispatch.led_policies, 0, sizeof(gateway_v3_dispatch.led_policies));
        memset(gateway_v3_dispatch.management, 0, sizeof(gateway_v3_dispatch.management));
        led_manifest_received_us = 0;
        ESP_LOGW(TAG, "Política LED vencida; salida deshabilitada hasta sincronizar");
    }
}
typedef struct {
    bool valid;
    bool pending;
    uint32_t generation;
    uint64_t captured_monotonic_us;
    tecla_wire_v3_header_t header;
    tecla_wire_v3_heartbeat_t heartbeat;
} gateway_node_presence_report_t;
static gateway_node_presence_report_t gateway_node_presence_reports[
    TECLA_WIRE_V3_MAX_BINDINGS];
typedef struct {
    bool valid;
    uint32_t firmware_node_id;
    uint8_t boot_id[16];
    uint32_t seq;
    uint8_t manifest_revision[32];
    uint8_t assignment_revision[32];
} gateway_pending_manifest_ack_t;
static gateway_pending_manifest_ack_t gateway_pending_manifest_acks[TECLA_GATEWAY_REGISTRY_MAX_NODES];
typedef struct {
    gateway_v3_rx_item_t heartbeat;
    uint8_t decision_reason;
    uint32_t next_wake_interval_seconds;
} gateway_command_wake_t;
typedef enum {
    GATEWAY_CANDIDATE_PENDING_RESERVED = 0,
    GATEWAY_CANDIDATE_PENDING_DUPLICATE,
    GATEWAY_CANDIDATE_PENDING_FULL,
    GATEWAY_CANDIDATE_PENDING_LOCK_FAILED
} gateway_candidate_pending_result_t;
static gateway_candidate_pending_result_t gateway_candidate_pending_reserve(
    const tecla_gateway_discovery_candidate_t *candidate)
{
    if (candidate == NULL || gateway_v3_mutex == NULL ||
        xSemaphoreTake(gateway_v3_mutex, pdMS_TO_TICKS(100U)) != pdTRUE)
        return GATEWAY_CANDIDATE_PENDING_LOCK_FAILED;
    size_t available = GATEWAY_CANDIDATE_PENDING_CAPACITY;
    for (size_t i = 0U; i < GATEWAY_CANDIDATE_PENDING_CAPACITY; ++i) {
        gateway_candidate_pending_key_t *key = &gateway_candidate_pending_keys[i];
        if (key->valid && key->firmware_node_id == candidate->firmware_node_id &&
            memcmp(key->mac, candidate->mac, ESP_NOW_ETH_ALEN) == 0) {
            xSemaphoreGive(gateway_v3_mutex);
            return GATEWAY_CANDIDATE_PENDING_DUPLICATE;
        }
        if (!key->valid && available == GATEWAY_CANDIDATE_PENDING_CAPACITY)
            available = i;
    }
    if (available == GATEWAY_CANDIDATE_PENDING_CAPACITY) {
        xSemaphoreGive(gateway_v3_mutex);
        return GATEWAY_CANDIDATE_PENDING_FULL;
    }
    gateway_candidate_pending_key_t *key = &gateway_candidate_pending_keys[available];
    key->valid = true;
    key->firmware_node_id = candidate->firmware_node_id;
    memcpy(key->mac, candidate->mac, ESP_NOW_ETH_ALEN);
    xSemaphoreGive(gateway_v3_mutex);
    return GATEWAY_CANDIDATE_PENDING_RESERVED;
}
static void gateway_candidate_pending_release(
    const tecla_gateway_discovery_candidate_t *candidate)
{
    if (candidate == NULL || gateway_v3_mutex == NULL ||
        xSemaphoreTake(gateway_v3_mutex, portMAX_DELAY) != pdTRUE) return;
    for (size_t i = 0U; i < GATEWAY_CANDIDATE_PENDING_CAPACITY; ++i) {
        gateway_candidate_pending_key_t *key = &gateway_candidate_pending_keys[i];
        if (key->valid && key->firmware_node_id == candidate->firmware_node_id &&
            memcmp(key->mac, candidate->mac, ESP_NOW_ETH_ALEN) == 0) {
            memset(key, 0, sizeof(*key));
            break;
        }
    }
    xSemaphoreGive(gateway_v3_mutex);
}
static bool enviar_ack_v3(void *context, const uint8_t destination_mac[6],
                          const uint8_t *frame, size_t frame_len);

static void actualizar_metricas_cola_v3_local(void)
{
    uint8_t pending = 0U;
    uint32_t evicted = 0U;
    if (gateway_v3_mutex != NULL &&
        xSemaphoreTake(gateway_v3_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        pending = gateway_v3_dispatch.queue_count;
        evicted = gateway_v3_dispatch.overflow_count;
        xSemaphoreGive(gateway_v3_mutex);
    }
    tecla_gateway_local_server_set_queue_metrics(
        __atomic_load_n(&gateway_v3_rx_dropped_total, __ATOMIC_RELAXED),
        pending, TECLA_WIRE_V3_VOLATILE_QUEUE_CAPACITY, evicted);
}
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

#if defined(CONFIG_TECLA_GATEWAY_ESPNOW_NODES_ENABLE) && CONFIG_TECLA_GATEWAY_ESPNOW_NODES_ENABLE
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

static int uuid_hex_digit(char value)
{
    if (value >= '0' && value <= '9') return value - '0';
    if (value >= 'a' && value <= 'f') return value - 'a' + 10;
    if (value >= 'A' && value <= 'F') return value - 'A' + 10;
    return -1;
}

static bool uuid_from_json(cJSON *value, uint8_t output[16])
{
    if (!cJSON_IsString(value) || value->valuestring == NULL ||
        strlen(value->valuestring) != 36U || output == NULL) return false;
    const char *text = value->valuestring;
    uint8_t decoded[16] = {0U};
    size_t byte_index = 0U;
    for (size_t i = 0U; i < 36U;) {
        if (i == 8U || i == 13U || i == 18U || i == 23U) {
            if (text[i] != '-') return false;
            ++i;
            continue;
        }
        if (i + 1U >= 36U || byte_index >= sizeof(decoded)) return false;
        const int high = uuid_hex_digit(text[i]);
        const int low = uuid_hex_digit(text[i + 1U]);
        if (high < 0 || low < 0) return false;
        decoded[byte_index++] = (uint8_t)((high << 4) | low);
        i += 2U;
    }
    if (byte_index != sizeof(decoded)) return false;
    memcpy(output, decoded, sizeof(decoded));
    return true;
}

static void uuid_to_text(const uint8_t uuid[16], char output[37])
{
    static const char hex[] = "0123456789abcdef";
    static const uint8_t hyphen_positions[] = {8U, 13U, 18U, 23U};
    size_t output_index = 0U;
    size_t byte_index = 0U;
    for (uint8_t position = 0U; position < 36U; ++position) {
        bool hyphen = false;
        for (size_t h = 0U; h < sizeof(hyphen_positions); ++h)
            if (position == hyphen_positions[h]) hyphen = true;
        if (hyphen) {
            output[position] = '-';
        } else {
            const uint8_t value = uuid[byte_index / 2U];
            output[position] = (byte_index % 2U) == 0U
                ? hex[value >> 4U] : hex[value & 0x0FU];
            ++byte_index;
        }
        ++output_index;
    }
    output[output_index] = '\0';
}

static bool decimal_field(const char *text, size_t offset, size_t width,
                          unsigned *value_out)
{
    if (text == NULL || value_out == NULL || width == 0U) return false;
    unsigned value = 0U;
    for (size_t i = 0U; i < width; ++i) {
        const char digit = text[offset + i];
        if (digit < '0' || digit > '9') return false;
        value = value * 10U + (unsigned)(digit - '0');
    }
    *value_out = value;
    return true;
}

// La API entrega vencimientos UTC; se interpretan sin depender del reloj del gateway.
static bool api_utc_epoch_seconds(cJSON *value, uint64_t *epoch_out)
{
    if (!cJSON_IsString(value) || value->valuestring == NULL || epoch_out == NULL)
        return false;
    const char *text = value->valuestring;
    const size_t length = strlen(text);
    if (length < 20U || text[4] != '-' || text[7] != '-' || text[10] != 'T' ||
        text[13] != ':' || text[16] != ':') return false;
    unsigned year = 0U, month = 0U, day = 0U;
    unsigned hour = 0U, minute = 0U, second = 0U;
    if (!decimal_field(text, 0U, 4U, &year) ||
        !decimal_field(text, 5U, 2U, &month) ||
        !decimal_field(text, 8U, 2U, &day) ||
        !decimal_field(text, 11U, 2U, &hour) ||
        !decimal_field(text, 14U, 2U, &minute) ||
        !decimal_field(text, 17U, 2U, &second) || year < 1970U ||
        month < 1U || month > 12U || hour > 23U || minute > 59U ||
        second > 59U) return false;
    static const uint8_t days_per_month[] =
        {31U, 28U, 31U, 30U, 31U, 30U, 31U, 31U, 30U, 31U, 30U, 31U};
    const bool leap_year = (year % 4U) == 0U &&
        ((year % 100U) != 0U || (year % 400U) == 0U);
    unsigned max_day = days_per_month[month - 1U];
    if (month == 2U && leap_year) ++max_day;
    if (day < 1U || day > max_day) return false;

    size_t suffix = 19U;
    if (suffix < length && text[suffix] == '.') {
        ++suffix;
        const size_t fraction_start = suffix;
        while (suffix < length && text[suffix] >= '0' && text[suffix] <= '9') ++suffix;
        if (suffix == fraction_start) return false;
    }
    if (suffix + 1U != length || text[suffix] != 'Z') return false;

    uint64_t days = 0U;
    for (unsigned y = 1970U; y < year; ++y)
        days += ((y % 4U) == 0U && ((y % 100U) != 0U || (y % 400U) == 0U))
            ? 366U : 365U;
    for (unsigned m = 1U; m < month; ++m) {
        days += days_per_month[m - 1U];
        if (m == 2U && leap_year) ++days;
    }
    days += day - 1U;
    *epoch_out = days * 86400U + (uint64_t)hour * 3600U +
        (uint64_t)minute * 60U + second;
    return *epoch_out != 0U;
}

static bool json_bool(cJSON *value, bool *output)
{
    if (!cJSON_IsBool(value) || output == NULL) return false;
    *output = cJSON_IsTrue(value);
    return true;
}

static bool construir_config_manifest_v3(
    uint32_t firmware_node_id,
    tecla_wire_v3_manifest_config_t *configuration_out);

static bool command_from_api_json(cJSON *dto,
                                  tecla_gateway_command_t *command_out)
{
    if (!cJSON_IsObject(dto) || command_out == NULL) return false;
    cJSON *type = cJSON_GetObjectItemCaseSensitive(dto, "tipo");
    cJSON *id = cJSON_GetObjectItemCaseSensitive(dto, "id");
    cJSON *command_id = cJSON_GetObjectItemCaseSensitive(dto, "command_id");
    cJSON *firmware_id = cJSON_GetObjectItemCaseSensitive(dto, "firmware_node_id");
    cJSON *expected = cJSON_GetObjectItemCaseSensitive(dto,
        "command_config_revision_expected");
    cJSON *target = cJSON_GetObjectItemCaseSensitive(dto,
        "command_config_revision_target");
    cJSON *expires = cJSON_GetObjectItemCaseSensitive(dto, "vence_at");
    cJSON *payload = cJSON_GetObjectItemCaseSensitive(dto, "payload");
    if (!cJSON_IsString(type) || type->valuestring == NULL ||
        strcmp(type->valuestring, "CONFIGURAR_NODO") != 0 ||
        !cJSON_IsObject(payload)) return false;

    uint8_t uuid[16] = {0U};
    uint8_t second_uuid[16] = {0U};
    const bool has_id = id != NULL;
    const bool has_command_id = command_id != NULL;
    if ((has_id && !uuid_from_json(id, uuid)) ||
        (has_command_id && !uuid_from_json(command_id, second_uuid)) ||
        (!has_id && !has_command_id) ||
        (has_id && has_command_id &&
         memcmp(uuid, second_uuid, sizeof(uuid)) != 0)) return false;
    if (!has_id) memcpy(uuid, second_uuid, sizeof(uuid));

    tecla_gateway_command_t command = {0};
    uint64_t expires_epoch = 0U;
    if (!json_u32(firmware_id, false, &command.firmware_node_id) ||
        !json_u32(expected, true, &command.config_revision_expected) ||
        !json_u32(target, false, &command.config_revision_target) ||
        command.config_revision_target <= command.config_revision_expected ||
        !api_utc_epoch_seconds(expires, &expires_epoch)) return false;
    memcpy(command.command_id, uuid, sizeof(uuid));
    command.expires_at_epoch_s = expires_epoch;

    tecla_wire_v3_manifest_config_t manifest = {0};
    bool manifest_ready = false;
    if (gateway_v3_mutex != NULL &&
        xSemaphoreTake(gateway_v3_mutex, pdMS_TO_TICKS(250U)) == pdTRUE) {
        manifest_ready = construir_config_manifest_v3(
            command.firmware_node_id, &manifest);
        xSemaphoreGive(gateway_v3_mutex);
    }
    if (!manifest_ready) return false;

    tecla_wire_v3_command_config_t wire = {0};
    memcpy(wire.command_id, uuid, sizeof(uuid));
    wire.command_config_revision_expected = command.config_revision_expected;
    wire.command_config_revision_target = command.config_revision_target;
    uint32_t sample_interval = 0U;
    cJSON *sample_interval_json = cJSON_GetObjectItemCaseSensitive(
        payload, "sample_interval_s");
    if (payload->child == NULL || payload->child != sample_interval_json ||
        payload->child->next != NULL ||
        !json_u32(sample_interval_json, false, &sample_interval))
        return false;
    if (sample_interval < 30U || sample_interval > UINT16_MAX) return false;
    wire.effective_mode = manifest.effective_mode;
    wire.sample_interval_s = (uint16_t)sample_interval;
    wire.management_poll_interval_s = manifest.management_poll_interval_s;
    wire.slot_count = manifest.slot_count;
    memcpy(wire.manifest_revision, manifest.manifest_revision,
           sizeof(wire.manifest_revision));
    memcpy(wire.assignment_revision, manifest.assignment_revision,
           sizeof(wire.assignment_revision));
    memcpy(wire.slots, manifest.slots, sizeof(wire.slots));

    if (!tecla_gateway_command_wire_config_to_queue(&wire, &command)) return false;
    *command_out = command;
    return true;
}

static esp_err_t gateway_command_http_json(esp_http_client_method_t method,
    const char *path, const char *request_body, int *http_status_out,
    cJSON **response_json_out)
{
    if (path == NULL || http_status_out == NULL || response_json_out == NULL ||
        TECLA_GATEWAY_SQL_ID == 0U || TECLA_GATEWAY_API_KEY[0] == '\0' ||
        network_settings.api_base_url[0] == '\0') return ESP_ERR_INVALID_STATE;
    *http_status_out = 0;
    *response_json_out = NULL;
    char url[TECLA_GATEWAY_API_URL_CAPACITY];
    if (tecla_gateway_api_url_build(network_settings.api_base_url, path,
            url, sizeof(url)) != TECLA_GATEWAY_URL_OK) return ESP_ERR_INVALID_ARG;
    gateway_manifest_http_body_t response = {0};
    response.body = calloc(1U, GATEWAY_COMMAND_RESPONSE_CAPACITY);
    if (response.body == NULL) return ESP_ERR_NO_MEM;
    response.capacity = GATEWAY_COMMAND_RESPONSE_CAPACITY;
    char gateway_id_header[16];
    (void)snprintf(gateway_id_header, sizeof(gateway_id_header), "%lu",
                   (unsigned long)TECLA_GATEWAY_SQL_ID);
    esp_http_client_config_t config = {
        .url = url,
        .method = method,
        .timeout_ms = GATEWAY_COMMAND_HTTP_TIMEOUT_MS,
        .event_handler = recibir_manifest_http,
        .user_data = &response,
    };
    esp_http_client_handle_t client = gateway_http_client_init(&config);
    if (client == NULL) {
        free(response.body);
        return ESP_FAIL;
    }
    esp_http_client_set_header(client, "X-Gateway-Id", gateway_id_header);
    esp_http_client_set_header(client, "X-Gateway-Key", TECLA_GATEWAY_API_KEY);
    if (method == HTTP_METHOD_POST) {
        if (request_body == NULL) {
            gateway_http_client_cleanup(client);
            free(response.body);
            return ESP_ERR_INVALID_ARG;
        }
        esp_http_client_set_header(client, "Content-Type", "application/json");
        esp_http_client_set_post_field(client, request_body,
                                       (int)strlen(request_body));
    }
    esp_err_t err = gateway_http_perform(client, http_status_out);
    gateway_http_client_cleanup(client);
    if (err == ESP_OK && response.overflow) err = ESP_ERR_INVALID_SIZE;
    if (err == ESP_OK && response.length > 0U) {
        *response_json_out = cJSON_ParseWithLength(response.body, response.length);
        if (*response_json_out == NULL) err = ESP_ERR_INVALID_RESPONSE;
    }
    free(response.body);
    return err;
}

static esp_err_t gateway_command_api_poll_pending(void)
{
    int status = 0;
    cJSON *response = NULL;
    const esp_err_t err = gateway_command_http_json(HTTP_METHOD_GET,
        "/gateway/v1/commands/pending", NULL, &status, &response);
    if (err != ESP_OK) return err;
    if (status != 200 || !cJSON_IsArray(response)) {
        cJSON_Delete(response);
        return ESP_ERR_INVALID_RESPONSE;
    }
    esp_err_t overall = ESP_OK;
    cJSON *item = NULL;
    cJSON_ArrayForEach(item, response) {
        cJSON *type = cJSON_GetObjectItemCaseSensitive(item, "tipo");
        if (!cJSON_IsString(type) || type->valuestring == NULL ||
            strcmp(type->valuestring, "CONFIGURAR_NODO") != 0) {
            ESP_LOGW(TAG, "Comando API no compatible con el firmware v3; se conserva en servidor");
            overall = ESP_ERR_NOT_SUPPORTED;
            continue;
        }
        tecla_gateway_command_t command = {0};
        uint32_t queue_sequence = 0U;
        if (!command_from_api_json(item, &command)) {
            ESP_LOGE(TAG, "DTO CONFIGURAR_NODO inválido; no se guarda ni envía");
            overall = ESP_ERR_INVALID_RESPONSE;
            continue;
        }
        const esp_err_t enqueue = tecla_gateway_command_queue_enqueue(
            &command, &queue_sequence);
        if (enqueue != ESP_OK) {
            ESP_LOGW(TAG, "No se pudo persistir comando %lu en la FIFO NVS (%s)",
                (unsigned long)command.firmware_node_id, esp_err_to_name(enqueue));
            overall = enqueue;
            continue;
        }
        ESP_LOGI(TAG, "Comando %lu del nodo %lu guardado/reconocido en FIFO NVS (secuencia local %lu)",
            (unsigned long)queue_sequence,
            (unsigned long)command.firmware_node_id,
            (unsigned long)queue_sequence);
    }
    cJSON_Delete(response);
    return overall;
}

typedef struct {
    char estado[32];
    char result_status[16];
    char ack_stage[24];
    bool assignment_active;
    uint32_t ttl_remaining_seconds;
    bool node_result_present;
    uint8_t node_boot_id[TECLA_GATEWAY_COMMAND_ID_BYTES];
    uint32_t node_sequence;
    uint32_t config_revision_applied;
    bool result_unknown_final;
    bool gateway_queue_terminal;
    bool remove_reported;
    uint64_t expired_at_epoch_s;
} gateway_command_remote_status_t;

static bool gateway_command_parse_status(cJSON *json,
    const tecla_gateway_command_t *command,
    gateway_command_remote_status_t *status_out)
{
    if (!cJSON_IsObject(json) || command == NULL || status_out == NULL) return false;
    uint8_t response_id[16] = {0U};
    if (!uuid_from_json(cJSON_GetObjectItemCaseSensitive(json, "command_id"),
                        response_id) ||
        memcmp(response_id, command->command_id, sizeof(response_id)) != 0) return false;
    uint32_t firmware_id = 0U;
    uint32_t expected = 0U;
    uint32_t target = 0U;
    if (!json_u32(cJSON_GetObjectItemCaseSensitive(json, "firmware_node_id"),
                  false, &firmware_id) || firmware_id != command->firmware_node_id ||
        !json_u32(cJSON_GetObjectItemCaseSensitive(json,
                  "command_config_revision_expected"), true, &expected) ||
        expected != command->config_revision_expected ||
        !json_u32(cJSON_GetObjectItemCaseSensitive(json,
                  "command_config_revision_target"), false, &target) ||
        target != command->config_revision_target) return false;

    gateway_command_remote_status_t status = {0};
    bool assignment_active = false;
    if (!json_text_copy(cJSON_GetObjectItemCaseSensitive(json, "estado"),
                        status.estado, sizeof(status.estado)) ||
        !json_text_copy(cJSON_GetObjectItemCaseSensitive(json, "result_status"),
                        status.result_status, sizeof(status.result_status)) ||
        !json_text_copy(cJSON_GetObjectItemCaseSensitive(json, "ack_stage"),
                        status.ack_stage, sizeof(status.ack_stage)) ||
        !json_bool(cJSON_GetObjectItemCaseSensitive(json, "assignment_active"),
                   &assignment_active) ||
        !json_u32(cJSON_GetObjectItemCaseSensitive(json,
                   "ttl_remaining_seconds"), true,
                   &status.ttl_remaining_seconds)) return false;
    status.assignment_active = assignment_active;
    cJSON *boot_field = cJSON_GetObjectItemCaseSensitive(json, "last_boot_id");
    cJSON *seq_field = cJSON_GetObjectItemCaseSensitive(json, "last_seq");
    const bool has_boot = boot_field != NULL && !cJSON_IsNull(boot_field);
    const bool has_seq = seq_field != NULL && !cJSON_IsNull(seq_field);
    if (has_boot != has_seq) return false;
    if (has_boot) {
        if (!uuid_from_json(boot_field, status.node_boot_id) ||
            !json_u32(seq_field, true, &status.node_sequence) ||
            status.node_sequence == UINT32_MAX) return false;
        status.node_result_present = true;
    }
    cJSON *applied_field = cJSON_GetObjectItemCaseSensitive(
        json, "applied_config_revision");
    if (applied_field != NULL && !cJSON_IsNull(applied_field) &&
        !json_u32(applied_field, true, &status.config_revision_applied)) return false;
    if ((strcmp(status.estado, "APLICADO_NODO") == 0 ||
         strcmp(status.estado, "RECHAZADO_NODO") == 0) &&
        !status.node_result_present) return false;
    cJSON *field = cJSON_GetObjectItemCaseSensitive(json, "result_unknown_final");
    if (field != NULL && !json_bool(field, &status.result_unknown_final)) return false;
    field = cJSON_GetObjectItemCaseSensitive(json, "gateway_queue_terminal");
    if (field != NULL && !json_bool(field, &status.gateway_queue_terminal)) return false;
    field = cJSON_GetObjectItemCaseSensitive(json, "remove_reported");
    if (field != NULL && !json_bool(field, &status.remove_reported)) return false;
    cJSON *expired = cJSON_GetObjectItemCaseSensitive(json, "expired_at");
    if (expired != NULL && !cJSON_IsNull(expired) &&
        !api_utc_epoch_seconds(expired, &status.expired_at_epoch_s)) return false;
    *status_out = status;
    return true;
}

static esp_err_t gateway_command_api_get_status(
    const tecla_gateway_command_t *command,
    gateway_command_remote_status_t *status_out)
{
    if (command == NULL || status_out == NULL) return ESP_ERR_INVALID_ARG;
    char command_id[37];
    char path[96];
    uuid_to_text(command->command_id, command_id);
    const int written = snprintf(path, sizeof(path),
        "/gateway/v1/commands/%s/status", command_id);
    if (written <= 0 || (size_t)written >= sizeof(path)) return ESP_ERR_INVALID_SIZE;
    int status_code = 0;
    cJSON *response = NULL;
    const esp_err_t err = gateway_command_http_json(HTTP_METHOD_GET, path,
        NULL, &status_code, &response);
    if (err != ESP_OK) return err;
    const bool valid = status_code == 200 &&
        gateway_command_parse_status(response, command, status_out);
    cJSON_Delete(response);
    return valid ? ESP_OK : (status_code == 404 ? ESP_ERR_NOT_FOUND : ESP_ERR_INVALID_RESPONSE);
}

static bool gateway_command_json_matches(cJSON *json,
                                         const tecla_gateway_command_t *command)
{
    uint8_t response_id[16] = {0U};
    uint32_t firmware_id = 0U;
    uint32_t expected = 0U;
    uint32_t target = 0U;
    return cJSON_IsObject(json) && command != NULL &&
        uuid_from_json(cJSON_GetObjectItemCaseSensitive(json, "command_id"),
                       response_id) &&
        memcmp(response_id, command->command_id, sizeof(response_id)) == 0 &&
        json_u32(cJSON_GetObjectItemCaseSensitive(json, "firmware_node_id"),
                 false, &firmware_id) && firmware_id == command->firmware_node_id &&
        json_u32(cJSON_GetObjectItemCaseSensitive(json,
                 "command_config_revision_expected"), true, &expected) &&
        expected == command->config_revision_expected &&
        json_u32(cJSON_GetObjectItemCaseSensitive(json,
                 "command_config_revision_target"), false, &target) &&
        target == command->config_revision_target;
}

static bool api_command_delivery_lease(
    const tecla_gateway_command_t *command,
    uint8_t lease_id_out[TECLA_GATEWAY_COMMAND_ID_BYTES],
    uint32_t *lease_seconds_out)
{
    if (command == NULL || lease_id_out == NULL || lease_seconds_out == NULL)
        return false;
    char command_id[37];
    char path[96];
    uuid_to_text(command->command_id, command_id);
    const int path_length = snprintf(path, sizeof(path),
        "/gateway/v1/commands/%s/lease", command_id);
    if (path_length <= 0 || (size_t)path_length >= sizeof(path)) return false;
    int http_status = 0;
    cJSON *response = NULL;
    const esp_err_t err = gateway_command_http_json(HTTP_METHOD_POST, path,
        "{}", &http_status, &response);
    if (err != ESP_OK || http_status != 200 ||
        !gateway_command_json_matches(response, command)) {
        cJSON_Delete(response);
        return false;
    }
    uint8_t lease_id[16] = {0U};
    uint32_t lease_seconds = 0U;
    const bool valid = uuid_from_json(cJSON_GetObjectItemCaseSensitive(response,
            "delivery_lease_id"), lease_id) &&
        json_u32(cJSON_GetObjectItemCaseSensitive(response,
            "lease_seconds_remaining"), false, &lease_seconds) &&
        lease_seconds <= (TECLA_GATEWAY_COMMAND_LEASE_MAX_MS / 1000U);
    cJSON_Delete(response);
    if (!valid) return false;
    memcpy(lease_id_out, lease_id, sizeof(lease_id));
    *lease_seconds_out = lease_seconds;
    return true;
}

static bool api_command_dispatch_authorization(
    const tecla_gateway_command_t *command,
    const uint8_t lease_id[TECLA_GATEWAY_COMMAND_ID_BYTES],
    uint64_t now_monotonic_ms,
    tecla_gateway_dispatch_authorization_t *authorization_out)
{
    if (command == NULL || lease_id == NULL || authorization_out == NULL)
        return false;
    char command_id[37];
    char lease_text[37];
    char path[100];
    uuid_to_text(command->command_id, command_id);
    uuid_to_text(lease_id, lease_text);
    const int path_length = snprintf(path, sizeof(path),
        "/gateway/v1/commands/%s/dispatch", command_id);
    if (path_length <= 0 || (size_t)path_length >= sizeof(path)) return false;
    cJSON *body = cJSON_CreateObject();
    if (body == NULL) return false;
    cJSON_AddStringToObject(body, "delivery_lease_id", lease_text);
    char *body_text = cJSON_PrintUnformatted(body);
    cJSON_Delete(body);
    if (body_text == NULL) return false;

    int http_status = 0;
    cJSON *response = NULL;
    const esp_err_t err = gateway_command_http_json(HTTP_METHOD_POST, path,
        body_text, &http_status, &response);
    cJSON_free(body_text);
    if (err != ESP_OK || http_status != 200 ||
        !gateway_command_json_matches(response, command)) {
        cJSON_Delete(response);
        return false;
    }

    bool delivery_authorized = false;
    uint32_t radio_budget = 0U;
    uint32_t attempts = 0U;
    uint32_t lease_seconds = 0U;
    uint8_t response_lease_id[16] = {0U};
    const bool valid = json_bool(cJSON_GetObjectItemCaseSensitive(response,
            "delivery_authorized"), &delivery_authorized) &&
        delivery_authorized &&
        json_u32(cJSON_GetObjectItemCaseSensitive(response,
            "radio_send_budget"), false, &radio_budget) && radio_budget == 1U &&
        json_u32(cJSON_GetObjectItemCaseSensitive(response,
            "delivery_attempts"), false, &attempts) &&
        attempts > command->attempts &&
        json_u32(cJSON_GetObjectItemCaseSensitive(response,
            "lease_seconds_remaining"), false, &lease_seconds) &&
        lease_seconds <= (TECLA_GATEWAY_COMMAND_LEASE_MAX_MS / 1000U) &&
        uuid_from_json(cJSON_GetObjectItemCaseSensitive(response,
            "delivery_lease_id"), response_lease_id) &&
        memcmp(response_lease_id, lease_id, TECLA_GATEWAY_COMMAND_ID_BYTES) == 0;
    if (valid) {
        tecla_gateway_dispatch_authorization_t authorization = {0};
        memcpy(authorization.command_id, command->command_id,
               sizeof(authorization.command_id));
        memcpy(authorization.delivery_lease_id, lease_id,
               sizeof(authorization.delivery_lease_id));
        authorization.firmware_node_id = command->firmware_node_id;
        authorization.config_revision_expected = command->config_revision_expected;
        authorization.config_revision_target = command->config_revision_target;
        authorization.delivery_attempts = attempts;
        authorization.radio_send_budget = (uint8_t)radio_budget;
        authorization.delivery_authorized = delivery_authorized;
        authorization.deadline_monotonic_ms = now_monotonic_ms +
            (uint64_t)lease_seconds * 1000U;
        *authorization_out = authorization;
    }
    cJSON_Delete(response);
    return valid;
}

typedef enum {
    GATEWAY_COMMAND_HTTP_ACK_RECEIVED = 1,
    GATEWAY_COMMAND_HTTP_ACK_APPLIED = 2,
    GATEWAY_COMMAND_HTTP_ACK_REJECTED = 3,
    GATEWAY_COMMAND_HTTP_ACK_UNKNOWN = 4
} gateway_command_http_ack_stage_t;

static bool gateway_command_api_post_ack(
    const tecla_gateway_command_t *command,
    gateway_command_http_ack_stage_t stage,
    int *http_status_out,
    cJSON **response_json_out)
{
    if (command == NULL || http_status_out == NULL || response_json_out == NULL)
        return false;
    char command_id[37];
    char path[96];
    uuid_to_text(command->command_id, command_id);
    const int path_length = snprintf(path, sizeof(path),
        "/gateway/v1/commands/%s/ack", command_id);
    if (path_length <= 0 || (size_t)path_length >= sizeof(path)) return false;
    cJSON *body = cJSON_CreateObject();
    if (body == NULL) return false;
    const char *stage_name = stage == GATEWAY_COMMAND_HTTP_ACK_RECEIVED ? "RECEIVED" :
        stage == GATEWAY_COMMAND_HTTP_ACK_APPLIED ? "APPLIED" :
        stage == GATEWAY_COMMAND_HTTP_ACK_REJECTED ? "REJECTED" :
        "NO_CONFIRMATION_UNKNOWN";
    cJSON_AddStringToObject(body, "stage", stage_name);
    cJSON_AddNumberToObject(body, "firmware_node_id", command->firmware_node_id);
    cJSON_AddNumberToObject(body, "command_config_revision_expected",
                            command->config_revision_expected);
    if (stage != GATEWAY_COMMAND_HTTP_ACK_UNKNOWN) {
        char boot_id[37];
        uuid_to_text(command->node_boot_id, boot_id);
        cJSON_AddStringToObject(body, "boot_id", boot_id);
        cJSON_AddNumberToObject(body, "seq", command->node_sequence);
        if (stage == GATEWAY_COMMAND_HTTP_ACK_APPLIED)
            cJSON_AddNumberToObject(body, "command_config_revision_applied",
                                    command->config_revision_applied);
        if (stage == GATEWAY_COMMAND_HTTP_ACK_REJECTED) {
            char message[64];
            const char *reason_name = "UNKNOWN";
            switch (command->result_code) {
            case 4U: reason_name = "MANIFEST_MISMATCH"; break;
            case 6U: reason_name = "CONFIG_REVISION_MISMATCH"; break;
            case 7U: reason_name = "UNSUPPORTED_SLOT"; break;
            case 10U: reason_name = "INVALID_STATE"; break;
            case 13U: reason_name = "COMMAND_ID_CONFLICT"; break;
            case 14U: reason_name = "PERSISTENCE_FAILURE"; break;
            default: break;
            }
            (void)snprintf(message, sizeof(message), "wire-v3 reason=%s code=%u",
                reason_name, (unsigned)command->result_code);
            cJSON_AddStringToObject(body, "message", message);
        }
    } else {
        uint8_t boot_bits = 0U;
        for (size_t i = 0U; i < sizeof(command->node_boot_id); ++i)
            boot_bits |= command->node_boot_id[i];
        if (boot_bits != 0U) {
            char boot_id[37];
            uuid_to_text(command->node_boot_id, boot_id);
            cJSON_AddStringToObject(body, "boot_id", boot_id);
            cJSON_AddNumberToObject(body, "seq", command->node_sequence);
        }
    }
    char *body_text = cJSON_PrintUnformatted(body);
    cJSON_Delete(body);
    if (body_text == NULL) return false;
    cJSON *response = NULL;
    const esp_err_t err = gateway_command_http_json(HTTP_METHOD_POST, path,
        body_text, http_status_out, &response);
    cJSON_free(body_text);
    if (err != ESP_OK) {
        cJSON_Delete(response);
        return false;
    }
    *response_json_out = response;
    return true;
}

static bool gateway_command_unknown_ack_parse(cJSON *json,
    const tecla_gateway_command_t *command,
    tecla_gateway_unknown_server_ack_t *ack_out)
{
    if (!cJSON_IsObject(json) || command == NULL || ack_out == NULL ||
        !gateway_command_json_matches(json, command)) return false;
    cJSON *result_status = cJSON_GetObjectItemCaseSensitive(json, "result_status");
    cJSON *ack_stage = cJSON_GetObjectItemCaseSensitive(json, "ack_stage");
    bool gateway_terminal = false;
    bool remove_reported = false;
    uint64_t expired_epoch = 0U;
    if (!cJSON_IsString(result_status) || result_status->valuestring == NULL ||
        strcmp(result_status->valuestring, "UNKNOWN") != 0 ||
        !cJSON_IsString(ack_stage) || ack_stage->valuestring == NULL ||
        strcmp(ack_stage->valuestring, "UNKNOWN_CONFIRMED") != 0 ||
        !json_bool(cJSON_GetObjectItemCaseSensitive(json, "gateway_queue_terminal"),
                   &gateway_terminal) ||
        !json_bool(cJSON_GetObjectItemCaseSensitive(json, "remove_reported"),
                   &remove_reported) || !gateway_terminal || !remove_reported ||
        !api_utc_epoch_seconds(cJSON_GetObjectItemCaseSensitive(json, "expired_at"),
                               &expired_epoch)) return false;
    memset(ack_out, 0, sizeof(*ack_out));
    memcpy(ack_out->command_id, command->command_id, sizeof(ack_out->command_id));
    ack_out->firmware_node_id = command->firmware_node_id;
    ack_out->config_revision_expected = command->config_revision_expected;
    ack_out->config_revision_target = command->config_revision_target;
    ack_out->result_status = TECLA_GATEWAY_RESULT_STATUS_UNKNOWN;
    ack_out->ack_stage = TECLA_GATEWAY_ACK_STAGE_UNKNOWN_CONFIRMED;
    ack_out->gateway_queue_terminal = gateway_terminal;
    ack_out->remove_reported = remove_reported;
    ack_out->expired_at_epoch_s = expired_epoch;
    return true;
}

static esp_err_t gateway_command_api_report_unknown(
    const tecla_gateway_command_t *command,
    const gateway_command_remote_status_t *remote_status)
{
    if (command == NULL || remote_status == NULL ||
        strcmp(remote_status->estado, "SIN_CONFIRMACION") != 0 ||
        remote_status->expired_at_epoch_s == 0U) return ESP_ERR_INVALID_STATE;
    tecla_gateway_server_unknown_t server_unknown = {0};
    memcpy(server_unknown.command_id, command->command_id,
           sizeof(server_unknown.command_id));
    server_unknown.firmware_node_id = command->firmware_node_id;
    server_unknown.config_revision_expected = command->config_revision_expected;
    server_unknown.config_revision_target = command->config_revision_target;
    server_unknown.expired_at_epoch_s = remote_status->expired_at_epoch_s;
    server_unknown.server_reports_unknown = true;
    esp_err_t err = tecla_gateway_command_queue_mark_server_unknown(
        command->queue_sequence, &server_unknown);
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) return err;

    int http_status = 0;
    cJSON *response = NULL;
    if (!gateway_command_api_post_ack(command, GATEWAY_COMMAND_HTTP_ACK_UNKNOWN,
            &http_status, &response)) return ESP_FAIL;
    tecla_gateway_unknown_server_ack_t ack = {0};
    bool confirmed = http_status == 200 &&
        gateway_command_unknown_ack_parse(response, command, &ack);
    bool final = false;
    if (http_status == 410) {
        cJSON *late_expired = cJSON_GetObjectItemCaseSensitive(response,
                                                               "late_ack_window_expired");
        bool late_flag = false;
        bool gateway_terminal = false;
        bool remove_reported = false;
        cJSON *result_status = cJSON_GetObjectItemCaseSensitive(response,
                                                                "result_status");
        final = json_bool(late_expired, &late_flag) && late_flag &&
            json_bool(cJSON_GetObjectItemCaseSensitive(response,
                "gateway_queue_terminal"), &gateway_terminal) && gateway_terminal &&
            json_bool(cJSON_GetObjectItemCaseSensitive(response,
                "remove_reported"), &remove_reported) && remove_reported &&
            cJSON_IsString(result_status) && result_status->valuestring != NULL &&
            strcmp(result_status->valuestring, "UNKNOWN") == 0;
        if (final) {
            memcpy(ack.command_id, command->command_id, sizeof(ack.command_id));
            ack.firmware_node_id = command->firmware_node_id;
            ack.config_revision_expected = command->config_revision_expected;
            ack.config_revision_target = command->config_revision_target;
            ack.result_status = TECLA_GATEWAY_RESULT_STATUS_UNKNOWN;
            ack.ack_stage = TECLA_GATEWAY_ACK_STAGE_UNKNOWN_CONFIRMED;
            ack.gateway_queue_terminal = true;
            ack.remove_reported = true;
            ack.expired_at_epoch_s = remote_status->expired_at_epoch_s;
            confirmed = true;
        }
    }
    cJSON_Delete(response);
    if (!confirmed) return ESP_ERR_INVALID_RESPONSE;
    err = tecla_gateway_command_queue_release_unknown(command->queue_sequence,
                                                       &ack);
    if (err != ESP_OK) return err;
    if (final) {
        const tecla_gateway_unknown_final_server_ack_t final_ack = {
            .command_id = {0U},
            .firmware_node_id = command->firmware_node_id,
            .config_revision_expected = command->config_revision_expected,
            .config_revision_target = command->config_revision_target,
            .result_unknown_final = true,
            .remove_reported = true,
        };
        tecla_gateway_unknown_final_server_ack_t mutable_final_ack = final_ack;
        memcpy(mutable_final_ack.command_id, command->command_id,
               sizeof(mutable_final_ack.command_id));
        err = tecla_gateway_command_queue_finalize_unknown_deadletter(
            &mutable_final_ack);
    }
    return err;
}

static esp_err_t gateway_command_api_report_result(
    const tecla_gateway_command_t *command)
{
    if (command == NULL) return ESP_ERR_INVALID_ARG;
    if (command->state == TECLA_GATEWAY_CMD_RECEIVED_NODE)
    {
        int http_status = 0;
        cJSON *response = NULL;
        const bool posted = gateway_command_api_post_ack(command,
            GATEWAY_COMMAND_HTTP_ACK_RECEIVED, &http_status, &response);
        cJSON_Delete(response);
        return posted && http_status == 200 ? ESP_OK : ESP_FAIL;
    }
    if (command->state != TECLA_GATEWAY_CMD_APPLIED &&
        command->state != TECLA_GATEWAY_CMD_REJECTED) return ESP_ERR_INVALID_STATE;

// Primero recupera respuestas perdidas; reporta el resultado terminal observado.
    gateway_command_remote_status_t remote = {0};
    esp_err_t err = gateway_command_api_get_status(command, &remote);
    if (err != ESP_OK) return err;
    const char *wanted_state = command->state == TECLA_GATEWAY_CMD_APPLIED
        ? "APLICADO_NODO" : "RECHAZADO_NODO";
    const char *wanted_result = command->state == TECLA_GATEWAY_CMD_APPLIED
        ? "APPLIED" : "REJECTED";
    const char *wanted_stage = command->state == TECLA_GATEWAY_CMD_APPLIED
        ? "APPLIED" : "REJECTED";
    if (strcmp(remote.estado, wanted_state) == 0 &&
        strcmp(remote.result_status, wanted_result) == 0 &&
        strcmp(remote.ack_stage, wanted_stage) == 0 &&
        remote.node_result_present &&
        remote.node_sequence == command->node_sequence &&
        memcmp(remote.node_boot_id, command->node_boot_id,
               sizeof(command->node_boot_id)) == 0 &&
        remote.config_revision_applied == command->config_revision_applied) {
        return tecla_gateway_command_queue_remove_reported(command->queue_sequence);
    }
    if (remote.result_unknown_final && remote.gateway_queue_terminal &&
        remote.remove_reported &&
        strcmp(remote.estado, "SIN_CONFIRMACION") == 0 &&
        strcmp(remote.result_status, "UNKNOWN") == 0) {
        return tecla_gateway_command_queue_remove_reported(command->queue_sequence);
    }

    if (strcmp(remote.estado, "RECIBIDO_NODO") != 0 &&
        strcmp(remote.estado, "RECIBIDO_GATEWAY") != 0 &&
        strcmp(remote.estado, "ENTREGADO") != 0 &&
        strcmp(remote.estado, "SIN_CONFIRMACION") != 0) return ESP_ERR_INVALID_STATE;

    int http_status = 0;
    cJSON *response = NULL;
    const gateway_command_http_ack_stage_t stage =
        command->state == TECLA_GATEWAY_CMD_APPLIED
            ? GATEWAY_COMMAND_HTTP_ACK_APPLIED
            : GATEWAY_COMMAND_HTTP_ACK_REJECTED;
    if (!gateway_command_api_post_ack(command, stage, &http_status, &response))
        return ESP_FAIL;
    if (http_status == 410 && cJSON_IsObject(response)) {
        bool final_unknown = false;
        bool queue_terminal = false;
        bool remove_reported = false;
        const bool final_ack =
            json_bool(cJSON_GetObjectItemCaseSensitive(response,
                       "late_ack_window_expired"), &final_unknown) &&
            json_bool(cJSON_GetObjectItemCaseSensitive(response,
                       "gateway_queue_terminal"), &queue_terminal) &&
            json_bool(cJSON_GetObjectItemCaseSensitive(response,
                       "remove_reported"), &remove_reported) &&
            final_unknown && queue_terminal && remove_reported;
        cJSON_Delete(response);
        if (final_ack)
            return tecla_gateway_command_queue_remove_reported(
                command->queue_sequence);
        return ESP_ERR_INVALID_RESPONSE;
    }
    cJSON_Delete(response);
    if (http_status != 200) return ESP_ERR_INVALID_RESPONSE;
    return tecla_gateway_command_queue_remove_reported(command->queue_sequence);
}

static esp_err_t gateway_command_reconcile_terminal_status(
    const tecla_gateway_command_t *command,
    const gateway_command_remote_status_t *remote_status)
{
    if (command == NULL || remote_status == NULL ||
        !remote_status->node_result_present) return ESP_ERR_INVALID_ARG;

    tecla_gateway_command_state_t state;
    if (strcmp(remote_status->estado, "APLICADO_NODO") == 0 &&
        strcmp(remote_status->result_status, "APPLIED") == 0 &&
        strcmp(remote_status->ack_stage, "APPLIED") == 0 &&
        remote_status->config_revision_applied == command->config_revision_target) {
        state = TECLA_GATEWAY_CMD_APPLIED;
    } else if (strcmp(remote_status->estado, "RECHAZADO_NODO") == 0 &&
               strcmp(remote_status->result_status, "REJECTED") == 0 &&
               strcmp(remote_status->ack_stage, "REJECTED") == 0) {
        state = TECLA_GATEWAY_CMD_REJECTED;
    } else {
        return ESP_ERR_INVALID_STATE;
    }

    tecla_gateway_server_terminal_result_t result = {0};
    memcpy(result.command_id, command->command_id, sizeof(result.command_id));
    memcpy(result.node_boot_id, remote_status->node_boot_id,
           sizeof(result.node_boot_id));
    result.firmware_node_id = command->firmware_node_id;
    result.config_revision_expected = command->config_revision_expected;
    result.config_revision_target = command->config_revision_target;
    result.config_revision_applied = remote_status->config_revision_applied;
    result.node_sequence = remote_status->node_sequence;
    result.state = state;

    const esp_err_t reconcile_err =
        tecla_gateway_command_queue_reconcile_server_result(
            command->queue_sequence, &result);
    if (reconcile_err != ESP_OK) return reconcile_err;
    return tecla_gateway_command_queue_remove_reported(command->queue_sequence);
}

static esp_err_t gateway_command_api_report_unknown_if_due(
    const tecla_gateway_command_t *command)
{
    gateway_command_remote_status_t remote_status = {0};
    const esp_err_t status_err = gateway_command_api_get_status(command,
                                                                 &remote_status);
    if (status_err != ESP_OK) return status_err;
    const esp_err_t terminal_err =
        gateway_command_reconcile_terminal_status(command, &remote_status);
    if (terminal_err == ESP_OK) return ESP_OK;
    if (terminal_err != ESP_ERR_INVALID_STATE) return terminal_err;
    if (strcmp(remote_status.estado, "SIN_CONFIRMACION") != 0 ||
        strcmp(remote_status.result_status, "UNKNOWN") != 0 ||
        remote_status.expired_at_epoch_s == 0U) return ESP_ERR_INVALID_STATE;
    return gateway_command_api_report_unknown(command, &remote_status);
}

static esp_err_t gateway_command_report_queue(void)
{
    tecla_gateway_command_t command = {0};
    esp_err_t err = tecla_gateway_command_queue_peek(&command);
    if (err == ESP_OK) {
        if (command.state == TECLA_GATEWAY_CMD_APPLIED ||
            command.state == TECLA_GATEWAY_CMD_REJECTED) {
            err = gateway_command_api_report_result(&command);
        } else if (command.state == TECLA_GATEWAY_CMD_NO_CONFIRMATION_UNKNOWN) {
            err = gateway_command_api_report_unknown_if_due(&command);
        } else if (command.state == TECLA_GATEWAY_CMD_RECEIVED_NODE) {
            static uint8_t received_reported_command[16];
            static uint8_t received_reported_boot[16];
            static uint32_t received_reported_seq;
            static bool received_reported_valid;
            const bool already_reported = received_reported_valid &&
                memcmp(received_reported_command, command.command_id, 16U) == 0 &&
                memcmp(received_reported_boot, command.node_boot_id, 16U) == 0 &&
                received_reported_seq == command.node_sequence;
            if (!already_reported) {
                int http_status = 0;
                cJSON *response = NULL;
                if (gateway_command_api_post_ack(&command,
                        GATEWAY_COMMAND_HTTP_ACK_RECEIVED,
                        &http_status, &response) && http_status == 200) {
                    memcpy(received_reported_command, command.command_id, 16U);
                    memcpy(received_reported_boot, command.node_boot_id, 16U);
                    received_reported_seq = command.node_sequence;
                    received_reported_valid = true;
                } else {
                    err = ESP_FAIL;
                }
                cJSON_Delete(response);
            }
            if (err == ESP_OK) {
                err = gateway_command_api_report_unknown_if_due(&command);
            }
        } else if (command.state == TECLA_GATEWAY_CMD_RECEIVED_GATEWAY ||
                   command.state == TECLA_GATEWAY_CMD_WAITING_NODE_ACK) {
            err = gateway_command_api_report_unknown_if_due(&command);
        }
        if (err != ESP_OK && err != ESP_ERR_INVALID_STATE && err != ESP_ERR_NOT_FOUND)
            ESP_LOGW(TAG, "No se pudo reconciliar comando %lu con la API (%s); se conserva en NVS",
                (unsigned long)command.queue_sequence, esp_err_to_name(err));
    } else if (err != ESP_ERR_NOT_FOUND) {
        ESP_LOGW(TAG, "No se pudo leer la cabeza de la FIFO de comandos (%s)",
                 esp_err_to_name(err));
    }

    uint8_t deadletter_count = 0U;
    if (tecla_gateway_command_queue_get_deadletter_count(&deadletter_count) != ESP_OK)
        return err;
    for (uint8_t i = 0U; i < deadletter_count; ++i) {
        memset(&command, 0, sizeof(command));
        if (tecla_gateway_command_queue_peek_deadletter(i, &command) != ESP_OK) continue;
        if (command.state == TECLA_GATEWAY_CMD_APPLIED ||
            command.state == TECLA_GATEWAY_CMD_REJECTED) {
            const esp_err_t report_err = gateway_command_api_report_result(&command);
            if (report_err != ESP_OK)
                ESP_LOGW(TAG, "ACK terminal tardío %lu sigue retenido localmente (%s)",
                    (unsigned long)command.queue_sequence, esp_err_to_name(report_err));
        } else if (command.state == TECLA_GATEWAY_CMD_UNKNOWN_CONFIRMED) {
            gateway_command_remote_status_t remote_status = {0};
            const esp_err_t status_err = gateway_command_api_get_status(
                &command, &remote_status);
            if (status_err == ESP_OK) {
                const esp_err_t terminal_err =
                    gateway_command_reconcile_terminal_status(&command,
                                                               &remote_status);
                if (terminal_err == ESP_OK) continue;
                if (terminal_err != ESP_ERR_INVALID_STATE)
                    ESP_LOGW(TAG, "No se pudo reconciliar resultado tardío %lu (%s)",
                        (unsigned long)command.queue_sequence,
                        esp_err_to_name(terminal_err));
            }
            if (status_err == ESP_OK && remote_status.result_unknown_final &&
                remote_status.gateway_queue_terminal && remote_status.remove_reported) {
                const tecla_gateway_unknown_final_server_ack_t final_ack = {
                    .firmware_node_id = command.firmware_node_id,
                    .config_revision_expected = command.config_revision_expected,
                    .config_revision_target = command.config_revision_target,
                    .result_unknown_final = true,
                    .remove_reported = true,
                };
                tecla_gateway_unknown_final_server_ack_t mutable_final_ack = final_ack;
                memcpy(mutable_final_ack.command_id, command.command_id,
                       sizeof(mutable_final_ack.command_id));
                const esp_err_t final_err =
                    tecla_gateway_command_queue_finalize_unknown_deadletter(
                        &mutable_final_ack);
                if (final_err != ESP_OK)
                    ESP_LOGW(TAG, "No se pudo retirar tombstone final %lu (%s)",
                        (unsigned long)command.queue_sequence, esp_err_to_name(final_err));
            }
        }
    }
    return err;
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
                    sizeof(local_sensor->sensor_firmware_id))) {
                (void)snprintf(local_sensor->sensor_firmware_id,
                    sizeof(local_sensor->sensor_firmware_id),
                    "slot-v3-%u", (unsigned)sensor->slot_code);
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

/* LED rules are optional. Unknown or inconsistent mappings always produce OFF. */
static tecla_wire_v3_led_policy_t parse_led_policy(cJSON *node,
    const tecla_gateway_telemetry_node_map_t *map)
{
    tecla_wire_v3_led_policy_t off = {0};
    cJSON *led = cJSON_GetObjectItemCaseSensitive(node, "led_control");
    if (led == NULL) return off;
    uint32_t mode = 0U;
    if (!cJSON_IsObject(led) ||
        !json_u32(cJSON_GetObjectItemCaseSensitive(led, "mode"), true, &mode) ||
        mode > 2U) return off;
    cJSON *rules = cJSON_GetObjectItemCaseSensitive(led, "rules");
    if (!cJSON_IsArray(rules)) return off;
    int count = cJSON_GetArraySize(rules);
    if ((mode == 2U && (count < 1 || count > (int)TECLA_WIRE_V3_MAX_LED_RULES)) ||
        (mode != 2U && count != 0)) return off;
    tecla_wire_v3_led_policy_t result = { .mode = (uint8_t)mode, .count = (uint8_t)count };
    int i = 0;
    cJSON *rule = NULL;
    cJSON_ArrayForEach(rule, rules) {
        cJSON *identity = cJSON_GetObjectItemCaseSensitive(rule, "sensor_firmware_id");
        cJSON *minimum = cJSON_GetObjectItemCaseSensitive(rule, "minimum");
        cJSON *maximum = cJSON_GetObjectItemCaseSensitive(rule, "maximum");
        uint32_t type_id = 0U, direction = 0U;
        if (!cJSON_IsString(identity) || identity->valuestring == NULL ||
            !cJSON_IsNumber(minimum) || !cJSON_IsNumber(maximum) ||
            !isfinite(minimum->valuedouble) || !isfinite(maximum->valuedouble) ||
            minimum->valuedouble >= maximum->valuedouble ||
            !json_u32(cJSON_GetObjectItemCaseSensitive(rule, "tipo_dato_id"), false, &type_id) ||
            !json_u32(cJSON_GetObjectItemCaseSensitive(rule, "direction"), false, &direction) ||
            direction > 2U) return off;
        uint8_t slot = tecla_gateway_telemetry_slot_code_for_identity(identity->valuestring);
        uint8_t measurement = 0U;
        for (uint8_t j = 0U; j < map->sensor_count; ++j) {
            const tecla_gateway_telemetry_sensor_map_t *s = &map->sensors[j];
            if (slot == 0U || s->slot_code != slot || s->administrative_state != TECLA_GATEWAY_ADMIN_OPERATIONAL) continue;
            for (uint8_t k = 1U; k <= TECLA_WIRE_V3_MAX_MEASUREMENTS; ++k)
                if (s->tipo_dato_ids[k] == type_id) measurement = k;
        }
        if (measurement == 0U || measurement == TECLA_WIRE_V3_MEASUREMENT_DIAGNOSTIC_MILLIVOLTS) return off;
        result.rules[i++] = (tecla_wire_v3_led_rule_t){ .slot_code = slot,
            .measurement_code = measurement, .direction = (uint8_t)direction,
            .minimum = (float)minimum->valuedouble, .maximum = (float)maximum->valuedouble };
        if (!isfinite(result.rules[i-1].minimum) || !isfinite(result.rules[i-1].maximum) ||
            result.rules[i-1].minimum >= result.rules[i-1].maximum) return off;
    }
    return result;
}

static bool manifest_to_registry(const char *json, size_t json_length,
                                 tecla_gateway_registry_snapshot_t *snapshot,
                                 tecla_gateway_telemetry_manifest_t *telemetry_manifest,
                                 tecla_gateway_local_manifest_node_t *local_nodes)
{
    if (json == NULL || snapshot == NULL || telemetry_manifest == NULL ||
        local_nodes == NULL || json_length == 0U) return false;
    memset(led_staging, 0, sizeof(led_staging));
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
            sample_interval < 30U || sample_interval > UINT16_MAX ||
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
        node_map->sensor_count = (uint8_t)sensor_count;
        local_node.firmware_node_id = firmware_node_id;
        local_node.sample_interval_seconds = sample_interval;
        local_node.management_poll_interval_seconds = management_poll_interval;
        /* Campo opcional: servidores anteriores no lo envían y el nodo se trata como de batería. */
        cJSON *power = cJSON_GetObjectItemCaseSensitive(node, "tipo_alimentacion");
        local_node.fixed_power = cJSON_IsString(power) && power->valuestring != NULL &&
            strcmp(power->valuestring, "CORRIENTE_DIRECTA") == 0;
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
                !json_text_copy(cJSON_GetObjectItemCaseSensitive(sensor, "estado_administrativo"),
                    local_sensor->administrative_state,
                    sizeof(local_sensor->administrative_state)) ||
                map_administrative_state(local_sensor->administrative_state, true) ==
                    TECLA_GATEWAY_ADMIN_UNKNOWN) {
                cJSON_Delete(root);
                return false;
            }
            // "ID en el firmware" sin distinguir mayúsculas: DHT22-1 = dht22-1.
            for (char *c = local_sensor->sensor_firmware_id; *c != '\0'; ++c)
                if (*c >= 'A' && *c <= 'Z') *c = (char)(*c - 'A' + 'a');
// Muestra la asignación desconocida, pero no la usa sin un mapeo válido.
            local_sensor->wire_slot_code = tecla_gateway_telemetry_slot_code_for_identity(
                local_sensor->sensor_firmware_id);
            if (local_sensor->wire_slot_code == 0U)
                ESP_LOGW(TAG, "Nodo %lu: sensor %lu con ID de firmware \"%s\" no reconocido; sus lecturas se descartarán. Use dht22-1, veml7700-1 o sen0193-1 a sen0193-4",
                    (unsigned long)firmware_node_id, (unsigned long)local_sensor->sensor_id,
                    local_sensor->sensor_firmware_id);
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
        led_staging[index] = parse_led_policy(node, node_map);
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
    if (ids == NULL || count == NULL || firmware_node_id == 0U ||
        *count >= TECLA_LOCAL_SERVER_MAX_NODES) return;
    for (uint8_t i = 0U; i < *count; ++i) if (ids[i] == firmware_node_id) return;
    ids[(*count)++] = firmware_node_id;
}

static uint8_t construir_ids_locales(uint32_t ids[TECLA_LOCAL_SERVER_MAX_NODES])
{
    if (ids == NULL) return 0U;
    memset(ids, 0, TECLA_LOCAL_SERVER_MAX_NODES * sizeof(ids[0]));
    uint8_t count = 0U;
#if defined(CONFIG_TECLA_GATEWAY_ESPNOW_NODES_ENABLE) && CONFIG_TECLA_GATEWAY_ESPNOW_NODES_ENABLE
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
#if defined(CONFIG_TECLA_GATEWAY_ESPNOW_NODES_ENABLE) && CONFIG_TECLA_GATEWAY_ESPNOW_NODES_ENABLE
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
#if TECLA_GATEWAY_V3_BINDING_COUNT > 0U
        for (uint8_t i = 0U; i < TECLA_GATEWAY_V3_BINDING_COUNT; ++i) {
            agregar_binding_pagina(nodes, &count, gateway_v3_bindings[i].firmware_node_id,
                                   gateway_v3_bindings[i].mac);
        }
#endif
    }
#endif
    for (uint32_t id = 2U; id <= 4U; id += 2U) {
        const uint8_t *mac = mac_autorizada(id);
#if defined(CONFIG_TECLA_GATEWAY_ESPNOW_NODES_ENABLE) && CONFIG_TECLA_GATEWAY_ESPNOW_NODES_ENABLE
        if (!gateway_registry_snapshot_invalid &&
            !gateway_registry_snapshot_found && mac != NULL)
            agregar_binding_pagina(nodes, &count, id, mac);
#else
        agregar_binding_pagina(nodes, &count, id, mac);
#endif
    }
    return tecla_gateway_local_server_update_node_registry(nodes, count, source);
}

static esp_err_t activar_manifiesto_prueba_local(void)
{
#if defined(CONFIG_TECLA_GATEWAY_TEST_OFFLINE_MANIFEST) && \
    CONFIG_TECLA_GATEWAY_TEST_OFFLINE_MANIFEST
    if (gateway_manifest_cache_found) {
        ESP_LOGW(TAG, "Prueba local omitida: ya existe un manifiesto guardado");
        return ESP_OK;
    }
    if (gateway_registry_snapshot_invalid ||
        TECLA_GATEWAY_V3_BINDING_COUNT != 2U ||
        !tecla_gateway_test_local_manifest_build(gateway_v3_bindings,
            (uint8_t)TECLA_GATEWAY_V3_BINDING_COUNT,
            &gateway_registry_snapshot, &gateway_telemetry_manifest_staging,
            gateway_manifest_local_nodes_staging) ||
        !make_manifest_cache(1U, &gateway_registry_snapshot,
            &gateway_telemetry_manifest_staging,
            gateway_manifest_local_nodes_staging,
            &gateway_manifest_cache_staging)) {
        ESP_LOGE(TAG, "Manifiesto de prueba inválido; no se abrirá comunicación con nodos");
        return ESP_ERR_INVALID_STATE;
    }

    gateway_registry_snapshot_found = true;
    gateway_manifest_cache_found = true;
    gateway_telemetry_manifest_history[0] = gateway_telemetry_manifest_staging;
    gateway_telemetry_current_manifest_slot = 0;
    memcpy(gateway_manifest_local_nodes, gateway_manifest_local_nodes_staging,
        sizeof(gateway_manifest_local_nodes));
    const esp_err_t registry_err = actualizar_registro_pagina_local(
        TECLA_LOCAL_REGISTRY_TEST_FIXTURE);
    if (registry_err != ESP_OK)
        ESP_LOGW(TAG, "No se pudo actualizar la tabla local de prueba (%s)",
            esp_err_to_name(registry_err));
    actualizar_inventario_manifest_local(gateway_manifest_local_nodes,
        gateway_registry_snapshot.node_count);
    ESP_LOGW(TAG, "Fixture local activo: nodos 2 y 4, IDs sintéticos, solo RAM; sin API ni escritura NVS");
#endif
    return ESP_OK;
}
static void wifi_event_handler(void *arg, esp_event_base_t event_base,
                               int32_t event_id, void *event_data)
{
    (void)arg;
    if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_START) {
        if (!local_ap_only_mode && sta_credentials_configured) {
            tecla_gateway_status_led_set_state(TECLA_GATEWAY_LED_WIFI_CONNECTING);
            esp_wifi_connect();
        } else {
            tecla_gateway_status_led_set_state(TECLA_GATEWAY_LED_LOCAL_ONLY);
        }
    } else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED) {
        xEventGroupClearBits(wifi_events, WIFI_CONNECTED_BIT);
        tecla_gateway_local_server_set_network_status(false);
        if (sta_credentials_configured) {
            const wifi_event_sta_disconnected_t *info =
                (const wifi_event_sta_disconnected_t *)event_data;
            const unsigned reason = info != NULL ? (unsigned)info->reason : 0U;
            const int rssi = info != NULL ? (int)info->rssi : 0;
            tecla_gateway_status_led_set_state(TECLA_GATEWAY_LED_WIFI_OFFLINE);
            if (wifi_initial_phase && !local_ap_only_mode &&
                wifi_initial_retries < WIFI_INITIAL_QUICK_RETRIES) {
                ++wifi_initial_retries;
                ESP_LOGW(TAG, "Wi-Fi STA no conectó (motivo %u, RSSI %d dBm); reintento inmediato %u de %u",
                         reason, rssi, (unsigned)wifi_initial_retries,
                         (unsigned)WIFI_INITIAL_QUICK_RETRIES);
                (void)esp_wifi_connect();
                return;
            }
            ESP_LOGW(TAG, "Wi-Fi STA desconectado (motivo %u, RSSI %d dBm); se programó un reintento con espera escalonada",
                     reason, rssi);
            xEventGroupSetBits(wifi_events, WIFI_RETRY_REQUEST_BIT);
        } else {
            tecla_gateway_status_led_set_state(TECLA_GATEWAY_LED_LOCAL_ONLY);
        }
    } else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        uint8_t channel = 0U;
        wifi_second_chan_t second_channel = WIFI_SECOND_CHAN_NONE;
        const esp_err_t channel_err = esp_wifi_get_channel(&channel, &second_channel);
        if (channel_err == ESP_OK)
            ESP_LOGI(TAG, "Wi-Fi conectado; el gateway y ESP-NOW siguen el canal %u del router",
                (unsigned)channel);
        else
            ESP_LOGW(TAG, "Wi-Fi conectado; no se pudo leer el canal actual (%s)",
                esp_err_to_name(channel_err));
        xEventGroupSetBits(wifi_events, WIFI_CONNECTED_BIT);
        tecla_gateway_local_server_set_network_status(true);
        tecla_gateway_status_led_set_state(
            network_settings.api_base_url[0] == '\0'
                ? TECLA_GATEWAY_LED_LOCAL_ONLY
                : TECLA_GATEWAY_LED_API_WAITING);
    }
}

static esp_err_t restaurar_wifi_en_canal_espnow(void)
{
    esp_err_t err = esp_wifi_stop();
    if (err != ESP_OK) return err;
    err = esp_wifi_set_mode(WIFI_MODE_APSTA);
    if (err != ESP_OK) return err;
    err = esp_wifi_set_config(WIFI_IF_AP, &gateway_ap_config);
    if (err != ESP_OK) return err;
    err = esp_wifi_start();
    if (err != ESP_OK) return err;

    uint8_t channel = 0U;
    wifi_second_chan_t second_channel = WIFI_SECOND_CHAN_NONE;
    err = esp_wifi_get_channel(&channel, &second_channel);
    if (err != ESP_OK) return err;
    return channel == TECLA_GATEWAY_ESPNOW_FALLBACK_CHANNEL ? ESP_OK : ESP_ERR_INVALID_STATE;
}

static void wifi_recovery_task(void *arg)
{
    (void)arg;
    uint8_t failed_attempts = 0U;

    for (;;) {
        if ((xEventGroupGetBits(wifi_events) & WIFI_CONNECTED_BIT) != 0U) {
            (void)xEventGroupWaitBits(wifi_events, WIFI_RETRY_REQUEST_BIT,
                pdTRUE, pdFALSE, portMAX_DELAY);
            if ((xEventGroupGetBits(wifi_events) & WIFI_CONNECTED_BIT) != 0U)
                continue;
        }

        const uint32_t delay_ms =
            tecla_gateway_wifi_retry_delay_ms(failed_attempts);
        ESP_LOGI(TAG, "Próximo intento Wi-Fi en %lu s; canal de respaldo local %u",
            (unsigned long)(delay_ms / 1000U),
            (unsigned)TECLA_GATEWAY_ESPNOW_FALLBACK_CHANNEL);
        vTaskDelay(pdMS_TO_TICKS(delay_ms));
        if ((xEventGroupGetBits(wifi_events) & WIFI_CONNECTED_BIT) != 0U)
            continue;
        (void)xEventGroupClearBits(wifi_events, WIFI_RETRY_REQUEST_BIT);

// Wi-Fi y ESP-NOW comparten radio; al conectarse, el gateway sigue el canal del router.
        local_ap_only_mode = false;
        tecla_gateway_status_led_set_state(TECLA_GATEWAY_LED_WIFI_CONNECTING);
        const esp_err_t connect_err = esp_wifi_connect();
        EventBits_t bits = 0U;
        if (connect_err == ESP_OK) {
            bits = xEventGroupWaitBits(wifi_events, WIFI_LINK_EVENT_BITS,
                pdFALSE, pdFALSE, pdMS_TO_TICKS(WIFI_RECONNECT_TIMEOUT_MS));
        }
        bits |= xEventGroupGetBits(wifi_events) & WIFI_LINK_EVENT_BITS;

        if ((bits & WIFI_CONNECTED_BIT) != 0U) {
            uint8_t channel = 0U;
            wifi_second_chan_t second_channel = WIFI_SECOND_CHAN_NONE;
            const esp_err_t channel_err = esp_wifi_get_channel(
                &channel, &second_channel);
            local_ap_only_mode = false;
            failed_attempts = 0U;
            if (channel_err == ESP_OK)
                ESP_LOGI(TAG, "Wi-Fi recuperado en el canal %u; ESP-NOW queda disponible ahí",
                    (unsigned)channel);
            else
                ESP_LOGI(TAG, "Wi-Fi recuperado; ESP-NOW usa el canal actual de la radio");
            continue;
        } else {
            local_ap_only_mode = true;
            xEventGroupClearBits(wifi_events, WIFI_CONNECTED_BIT);
            tecla_gateway_local_server_set_network_status(false);
            tecla_gateway_status_led_set_state(TECLA_GATEWAY_LED_WIFI_OFFLINE);
            if (connect_err != ESP_OK)
                ESP_LOGW(TAG, "No se pudo iniciar la reconexión Wi-Fi (%s)",
                    esp_err_to_name(connect_err));
            else
                ESP_LOGW(TAG, "Wi-Fi sigue sin conexión; se conserva la página local y ESP-NOW");
// Si falla la conexión, vuelve al canal de respaldo; al reconectar seguirá al router.
            (void)esp_wifi_disconnect();
            const esp_err_t restore_err = restaurar_wifi_en_canal_espnow();
            if (restore_err != ESP_OK)
                ESP_LOGE(TAG, "No se pudo restaurar AP/ESP-NOW al canal previsto (%s)",
                    esp_err_to_name(restore_err));
        }

        if (failed_attempts < UINT8_MAX) ++failed_attempts;
        (void)xEventGroupClearBits(wifi_events, WIFI_RETRY_REQUEST_BIT);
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
    if (sta_credentials_configured) esp_netif_create_default_wifi_sta();
    esp_netif_create_default_wifi_ap();

    const wifi_init_config_t init_config = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&init_config));
#if defined(CONFIG_TECLA_GATEWAY_WIFI_COUNTRY_CODE)
// Debe coincidir con el país de la instalación y de los nodos.
    ESP_ERROR_CHECK(esp_wifi_set_country_code(
        CONFIG_TECLA_GATEWAY_WIFI_COUNTRY_CODE, false));
#endif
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
// Cero permite buscar el router en todos los canales permitidos.
    wifi_config.sta.channel = 0U;
    wifi_config.sta.threshold.authmode = network_settings.wifi_password[0] == '\0'
        ? WIFI_AUTH_OPEN : WIFI_AUTH_WPA2_PSK;
// Acepta routers WPA2/WPA3 de transición sin exigir PMF.
    wifi_config.sta.pmf_cfg.capable = true;
    wifi_config.sta.pmf_cfg.required = false;
    gateway_ap_config = (wifi_config_t){0};
    // SSID y contraseña del punto de acceso: lo guardado desde la página local o,
    // si no hay nada guardado, los valores de compilación.
    tecla_gateway_ap_settings_t ap_settings = {0};
    bool ap_custom = false;
    const esp_err_t ap_load_err = tecla_gateway_ap_settings_load(&ap_settings,
        TECLA_GATEWAY_LOCAL_AP_SSID, TECLA_GATEWAY_LOCAL_AP_PASSWORD, &ap_custom);
    if (ap_load_err != ESP_OK) {
        ESP_LOGW(TAG, "Punto de acceso guardado no válido (%s); se usan los valores por defecto",
                 esp_err_to_name(ap_load_err));
        (void)tecla_gateway_ap_settings_load(&ap_settings, TECLA_GATEWAY_LOCAL_AP_SSID,
            TECLA_GATEWAY_LOCAL_AP_PASSWORD, NULL);
        ap_custom = false;
    }
    if (ap_custom && !tecla_gateway_ap_settings_valid(&ap_settings)) ap_custom = false;
    ESP_LOGI(TAG, "Punto de acceso local: SSID \"%s\" (%s)", ap_settings.ssid,
             ap_custom ? "guardado en el gateway" : "por defecto");
    gateway_ap_is_custom = ap_custom;
    (void)snprintf(gateway_ap_ssid, sizeof(gateway_ap_ssid), "%s", ap_settings.ssid);
    const size_t ap_ssid_length = strlen(ap_settings.ssid);
    if (ap_ssid_length == 0U || ap_ssid_length > sizeof(gateway_ap_config.ap.ssid))
        return ESP_ERR_INVALID_SIZE;
    memcpy(gateway_ap_config.ap.ssid, ap_settings.ssid, ap_ssid_length);
    gateway_ap_config.ap.ssid_len = (uint8_t)ap_ssid_length;
    const size_t ap_password_length = strlen(ap_settings.password);
    if (ap_password_length < 8U ||
        ap_password_length >= sizeof(gateway_ap_config.ap.password) ||
        TECLA_GATEWAY_LOCAL_AP_MAX_CONNECTIONS < 1 ||
        TECLA_GATEWAY_LOCAL_AP_MAX_CONNECTIONS > 4)
        return ESP_ERR_INVALID_ARG;
    memcpy(gateway_ap_config.ap.password, ap_settings.password,
           ap_password_length);
    gateway_ap_config.ap.password[ap_password_length] = '\0';
    gateway_ap_config.ap.channel = TECLA_GATEWAY_ESPNOW_FALLBACK_CHANNEL;
    gateway_ap_config.ap.max_connection = (uint8_t)TECLA_GATEWAY_LOCAL_AP_MAX_CONNECTIONS;
    gateway_ap_config.ap.authmode = WIFI_AUTH_WPA2_PSK;
    const wifi_mode_t wifi_mode =
#if defined(CONFIG_TECLA_GATEWAY_ESPNOW_NODES_ENABLE) && CONFIG_TECLA_GATEWAY_ESPNOW_NODES_ENABLE
        WIFI_MODE_APSTA;
#else
        (sta_credentials_configured ? WIFI_MODE_APSTA : WIFI_MODE_AP);
#endif
    ESP_ERROR_CHECK(esp_wifi_set_mode(wifi_mode));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &gateway_ap_config));
    if (sta_credentials_configured) {
        ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi_config));
    }
    wifi_initial_retries = 0U;
    wifi_initial_phase = sta_credentials_configured;
    ESP_ERROR_CHECK(esp_wifi_start());
#if defined(CONFIG_TECLA_GATEWAY_WIFI_24GHZ_ONLY) && \
    CONFIG_TECLA_GATEWAY_WIFI_24GHZ_ONLY
    ESP_ERROR_CHECK(esp_wifi_set_band_mode(WIFI_BAND_MODE_2G_ONLY));
    ESP_LOGI(TAG, "Wi-Fi limitado a 2.4 GHz para mantener ESP-NOW con los nodos");
#endif
    ESP_ERROR_CHECK(esp_wifi_set_ps(WIFI_PS_NONE));

    uint32_t local_node_ids[TECLA_LOCAL_SERVER_MAX_NODES] = {0U};
    const uint8_t local_node_count = construir_ids_locales(local_node_ids);
    ESP_ERROR_CHECK(tecla_gateway_local_server_start(&rssi_monitor, gateway_diagnostics_mutex,
#if defined(CONFIG_TECLA_GATEWAY_ESPNOW_NODES_ENABLE) && CONFIG_TECLA_GATEWAY_ESPNOW_NODES_ENABLE
        &gateway_average_cache,
#else
        NULL,
#endif
#if defined(CONFIG_TECLA_GATEWAY_ESPNOW_NODES_ENABLE) && CONFIG_TECLA_GATEWAY_ESPNOW_NODES_ENABLE
        &gateway_local_telemetry_cache,
#else
        NULL,
#endif
        local_node_ids, local_node_count, &network_settings));
    tecla_gateway_local_server_set_ap_info(gateway_ap_ssid, gateway_ap_is_custom);
    const esp_err_t local_registry_err = actualizar_registro_pagina_local(
        TECLA_LOCAL_REGISTRY_COMPILED_FALLBACK);
    if (local_registry_err != ESP_OK)
        ESP_LOGW(TAG, "La página conserva su lista inicial; no se actualizó el origen del registro (%s)",
                 esp_err_to_name(local_registry_err));
#if defined(CONFIG_TECLA_GATEWAY_ESPNOW_NODES_ENABLE) && CONFIG_TECLA_GATEWAY_ESPNOW_NODES_ENABLE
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
        if (channel != TECLA_GATEWAY_ESPNOW_FALLBACK_CHANNEL) return ESP_ERR_INVALID_STATE;
        return ESP_OK;
    }
    const EventBits_t bits = xEventGroupWaitBits(wifi_events, WIFI_CONNECTED_BIT,
        pdFALSE, pdFALSE, pdMS_TO_TICKS(WIFI_CONNECT_TIMEOUT_MS));
    wifi_initial_phase = false;
    if ((bits & WIFI_CONNECTED_BIT) == 0U) {
        ESP_LOGW(TAG, "STA sin conexión en timeout; se mantiene servicio local y se reintentará periódicamente (canal ESP-NOW %u)",
                 (unsigned)TECLA_GATEWAY_ESPNOW_FALLBACK_CHANNEL);
        local_ap_only_mode = true;
        tecla_gateway_status_led_set_state(TECLA_GATEWAY_LED_WIFI_OFFLINE);
        tecla_gateway_local_server_set_network_status(false);
        ESP_ERROR_CHECK(restaurar_wifi_en_canal_espnow());
        return ESP_OK;
    }

    ESP_ERROR_CHECK(esp_wifi_get_channel(&channel, &second_channel));
    ESP_LOGI(TAG, "Wi-Fi conectado; canal del router/ESP-NOW %u; API central %s",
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
// El primer byte identifica el formato de la trama.
#if defined(CONFIG_TECLA_GATEWAY_ESPNOW_NODES_ENABLE) && CONFIG_TECLA_GATEWAY_ESPNOW_NODES_ENABLE
    if (data[0] == TECLA_WIRE_V3_VERSION) {
        if (!gateway_v3_ready || info->rx_ctrl == NULL ||
            len > (int)TECLA_WIRE_V3_MAX_FRAME_SIZE) return;
        gateway_v3_rx_item_t item = {0};
        memcpy(item.source_mac, info->src_addr, ESP_NOW_ETH_ALEN);
        item.rssi_dbm = (int8_t)info->rx_ctrl->rssi;
        item.captured_monotonic_us = (uint64_t)esp_timer_get_time();
        item.frame_len = (uint16_t)len;
        memcpy(item.frame, data, (size_t)len);
// La recepción solo encola; otra tarea procesa y descarta lo más antiguo si se llena.
        bool frame_queued = xQueueSendToBack(
            gateway_v3_rx_queue, &item, 0U) == pdTRUE;
        if (!frame_queued) {
            gateway_v3_rx_item_t discarded;
            if (xQueueReceive(gateway_v3_rx_queue, &discarded, 0U) == pdTRUE) {
                (void)__atomic_add_fetch(&gateway_v3_rx_dropped_total, 1U,
                                         __ATOMIC_RELAXED);
                frame_queued = xQueueSendToBack(
                    gateway_v3_rx_queue, &item, 0U) == pdTRUE;
                if (!frame_queued)
                    (void)__atomic_add_fetch(&gateway_v3_rx_dropped_total, 1U,
                                             __ATOMIC_RELAXED);
            } else {
                (void)__atomic_add_fetch(&gateway_v3_rx_dropped_total, 1U,
                                         __ATOMIC_RELAXED);
            }
        }
        if (frame_queued)
            tecla_gateway_status_led_show_activity(
                TECLA_GATEWAY_LED_ACTIVITY_NODE_FRAME);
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
    } else {
        tecla_gateway_status_led_show_activity(
            TECLA_GATEWAY_LED_ACTIVITY_NODE_FRAME);
    }
}

#if defined(CONFIG_TECLA_GATEWAY_ESPNOW_NODES_ENABLE) && CONFIG_TECLA_GATEWAY_ESPNOW_NODES_ENABLE
static bool enviar_ack_v3(void *context, const uint8_t destination_mac[6],
                          const uint8_t *frame, size_t frame_len)
{
    (void)context;
    return tecla_gateway_espnow_tx_send_and_wait(destination_mac, frame, frame_len) == ESP_OK;
}

static void registrar_rssi_v3(const gateway_v3_rx_item_t *item,
                              uint32_t firmware_node_id)
{
    if (item == NULL || gateway_diagnostics_mutex == NULL ||
        xSemaphoreTake(gateway_diagnostics_mutex, pdMS_TO_TICKS(100)) != pdTRUE) return;
    (void)tecla_rssi_monitor_record(&rssi_monitor, firmware_node_id,
        item->rssi_dbm, item->captured_monotonic_us);
    xSemaphoreGive(gateway_diagnostics_mutex);
}

// El mutex mantiene juntos la configuración y los hashes del mismo manifiesto.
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
    if (tecla_gateway_espnow_tx_send_and_wait(item->source_mac, frame, frame_len) != ESP_OK) return false;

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

#if defined(CONFIG_TECLA_GATEWAY_ESPNOW_NODES_ENABLE) && CONFIG_TECLA_GATEWAY_ESPNOW_NODES_ENABLE
// El mutex evita que cambie el mapeo mientras se guarda el diagnóstico local.
static void cache_local_maintenance_frame_locked(
    const gateway_v3_rx_item_t *item,
    const tecla_wire_v3_header_t *header,
    const tecla_wire_v3_telemetry_t *telemetry)
{
    if (item == NULL || header == NULL || telemetry == NULL || gateway_diagnostics_mutex == NULL)
        return;
    const tecla_gateway_telemetry_manifest_t *matched = NULL;
    for (uint8_t i = 0U; i < GATEWAY_MANIFEST_HISTORY_SLOTS; ++i) {
        const tecla_gateway_telemetry_manifest_t *candidate =
            &gateway_telemetry_manifest_history[i];
        if (candidate->valid &&
            memcmp(candidate->manifest_revision, telemetry->manifest_revision, 32U) == 0 &&
            memcmp(candidate->assignment_revision, telemetry->assignment_revision, 32U) == 0) {
            matched = candidate;
            break;
        }
    }
    if (matched == NULL) return;
    if (xSemaphoreTake(gateway_diagnostics_mutex, portMAX_DELAY) != pdTRUE) return;
    const tecla_gateway_cache_status_t status =
        tecla_gateway_telemetry_cache_store_frame(&gateway_local_telemetry_cache,
            matched, header, telemetry, item->captured_monotonic_us,
            (uint64_t)esp_timer_get_time());
    xSemaphoreGive(gateway_diagnostics_mutex);
    if (status != TECLA_CACHE_OK && status != TECLA_CACHE_DUPLICATE &&
        status != TECLA_CACHE_FILTERED) {
        ESP_LOGW(TAG, "Diagnóstico local no almacenado (%u)",
                 (unsigned)status);
    }
}
#endif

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
            if (gateway_command_worker_task != NULL)
                xTaskNotifyGive(gateway_command_worker_task);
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

static bool gateway_api_configured(void)
{
#if defined(CONFIG_TECLA_GATEWAY_TEST_OFFLINE_MANIFEST) && \
    CONFIG_TECLA_GATEWAY_TEST_OFFLINE_MANIFEST
    return false;
#else
    return TECLA_GATEWAY_SQL_ID != 0U && TECLA_GATEWAY_API_KEY[0] != '\0' &&
        network_settings.api_base_url[0] != '\0';
#endif
}

static bool gateway_command_api_available(void)
{
    return gateway_command_storage_ready && gateway_api_configured() &&
        wifi_events != NULL &&
        (xEventGroupGetBits(wifi_events) & WIFI_CONNECTED_BIT) != 0U;
}
static bool gateway_command_wake_has_cached_response(
    const gateway_command_wake_t *wake,
    const tecla_wire_v3_header_t *header)
{
    if (wake == NULL || header == NULL || gateway_v3_mutex == NULL ||
        xSemaphoreTake(gateway_v3_mutex, pdMS_TO_TICKS(100)) != pdTRUE)
        return false;
    bool found = false;
    for (uint8_t i = 0U; i < gateway_v3_dispatch.binding_count; ++i) {
        const tecla_wire_v3_binding_t *binding = &gateway_v3_dispatch.bindings[i];
        const tecla_wire_v3_management_session_t *session =
            &gateway_v3_dispatch.management[i];
        if (binding->firmware_node_id == header->firmware_node_id &&
            memcmp(binding->mac, wake->heartbeat.source_mac,
                   ESP_NOW_ETH_ALEN) == 0 && session->valid &&
            session->wake_seq == header->seq &&
            memcmp(session->boot_id, header->boot_id, sizeof(session->boot_id)) == 0) {
            found = true;
            break;
        }
    }
    xSemaphoreGive(gateway_v3_mutex);
    return found;
}

static uint32_t gateway_next_wake_interval_seconds(
    const tecla_wire_v3_manifest_config_t *configuration,
    uint8_t effective_mode, uint8_t battery_percent, bool fixed_power)
{
    if (configuration == NULL) return 30U;
#if defined(CONFIG_TECLA_GATEWAY_TEST_FAST_CADENCE_30S) && \
    CONFIG_TECLA_GATEWAY_TEST_FAST_CADENCE_30S
    // El aviso de prueba de la página local debe coincidir con la instrucción
    // de gestión enviada al nodo, aunque el manifiesto central indique 600 s.
    if (effective_mode == 1U) return 30U;
#endif
    // La cadencia la decide la configuración local del gateway (página local):
    // el intervalo del nivel de batería tal cual, o el de corriente directa.
    // El sample_interval_s del manifiesto ya no la determina. Se aplica igual en
    // modo operativo y en gestión, para no imponer 600 s si se configuró menos.
    (void)configuration;
    (void)effective_mode;
    tecla_battery_cadence_config_t cadence_config = {0};
    if (tecla_gateway_local_server_get_battery_cadence_config(&cadence_config) != ESP_OK)
        tecla_battery_cadence_get_default_config(&cadence_config);
    uint32_t interval_seconds = 0U;
    if (!tecla_battery_cadence_local_interval(&cadence_config, fixed_power,
            battery_percent <= 100U, (float)battery_percent, &interval_seconds))
        return 600U;
    return interval_seconds;
}

static bool gateway_command_finish_management_wake(
    const gateway_command_wake_t *wake, uint8_t decision_reason)
{
    if (wake == NULL || esp_timer_get_time() -
            (int64_t)wake->heartbeat.captured_monotonic_us >=
                (int64_t)GATEWAY_COMMAND_WAKE_BUDGET_MS * 1000)
        return false;
    tecla_wire_v3_header_t header = {0};
    tecla_wire_v3_message_t message = {0};
    if (tecla_wire_v3_decode_typed(wake->heartbeat.frame,
            wake->heartbeat.frame_len, &header, &message) != TECLA_WIRE_V3_OK ||
        header.type != TECLA_WIRE_V3_HEARTBEAT) return false;

    uint8_t action = 0U;
    uint8_t reason = 0U;
    tecla_wire_v3_dispatch_status_t status = TECLA_WIRE_V3_DISPATCH_INVALID_ARGUMENT;
    if (gateway_v3_mutex == NULL ||
        xSemaphoreTake(gateway_v3_mutex, pdMS_TO_TICKS(250)) != pdTRUE)
        return false;
    led_expire_if_needed();
    status = tecla_wire_v3_gateway_dispatch_management(&gateway_v3_dispatch,
        wake->heartbeat.source_mac, wake->heartbeat.frame,
        wake->heartbeat.frame_len, decision_reason,
        wake->next_wake_interval_seconds, &action, &reason,
        enviar_ack_v3, NULL);
    xSemaphoreGive(gateway_v3_mutex);

    if (status == TECLA_WIRE_V3_DISPATCH_ACCEPTED ||
        status == TECLA_WIRE_V3_DISPATCH_DUPLICATE) {
        registrar_rssi_v3(&wake->heartbeat, header.firmware_node_id);
        const esp_err_t record_err =
            tecla_gateway_local_server_record_management_instruction(
                header.firmware_node_id, header.boot_id, header.seq,
                action, reason, true,
                wake->heartbeat.captured_monotonic_us);
        if (record_err != ESP_OK && record_err != ESP_ERR_NOT_FOUND)
            ESP_LOGW(TAG, "Instrucción local del nodo %lu no se actualizó (%s)",
                (unsigned long)header.firmware_node_id, esp_err_to_name(record_err));
        ESP_LOGI(TAG, "Respuesta de gestión al nodo %lu: %s (motivo %u)",
            (unsigned long)header.firmware_node_id,
            action == TECLA_WIRE_V3_SAMPLE_REQUEST ? "medir" : "omitir medición",
            (unsigned)reason);
        return true;
    }
    if (status == TECLA_WIRE_V3_DISPATCH_ACK_TX_FAILED)
        (void)tecla_gateway_local_server_record_management_instruction(
            header.firmware_node_id, header.boot_id, header.seq,
            action, reason, false, wake->heartbeat.captured_monotonic_us);
    else
        ESP_LOGW(TAG, "No se respondió al heartbeat del nodo %lu (%u)",
            (unsigned long)header.firmware_node_id, (unsigned)status);
    return false;
}

static bool gateway_command_peek_for_node(uint32_t firmware_node_id,
                                           tecla_gateway_command_t *command_out)
{
    if (firmware_node_id == 0U || command_out == NULL ||
        !gateway_command_storage_ready) return false;
    if (tecla_gateway_command_queue_peek(command_out) != ESP_OK) return false;
    return command_out->firmware_node_id == firmware_node_id;
}

static void gateway_command_wait_for_node_result(
    const tecla_gateway_command_t *command, int64_t wake_deadline_us)
{
    if (command == NULL) return;
    for (;;) {
        tecla_gateway_command_t current = {0};
        const esp_err_t peek = tecla_gateway_command_queue_peek(&current);
        if (peek != ESP_OK || current.queue_sequence != command->queue_sequence ||
            current.state == TECLA_GATEWAY_CMD_APPLIED ||
            current.state == TECLA_GATEWAY_CMD_REJECTED ||
            current.state == TECLA_GATEWAY_CMD_NO_CONFIRMATION_UNKNOWN ||
            current.state == TECLA_GATEWAY_CMD_UNKNOWN_CONFIRMED) return;
        const int64_t now_us = esp_timer_get_time();
        if (now_us >= wake_deadline_us) break;
        const uint32_t remaining_ms =
            (uint32_t)((wake_deadline_us - now_us + 999) / 1000);
        const uint32_t wait_ms = remaining_ms < 100U ? remaining_ms : 100U;
        (void)ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(wait_ms == 0U ? 1U : wait_ms));
    }

    tecla_gateway_command_t current = {0};
    if (tecla_gateway_command_queue_peek(&current) == ESP_OK &&
        current.queue_sequence == command->queue_sequence &&
        (current.state == TECLA_GATEWAY_CMD_WAITING_NODE_ACK ||
         current.state == TECLA_GATEWAY_CMD_RECEIVED_NODE)) {
        const esp_err_t retry = tecla_gateway_command_queue_mark_retry(
            current.queue_sequence);
        if (retry != ESP_OK)
            ESP_LOGW(TAG, "Orden %lu sigue pendiente tras vencer ventana del nodo (%s)",
                (unsigned long)current.queue_sequence, esp_err_to_name(retry));
    }
}

static void gateway_command_handle_wake(const gateway_command_wake_t *wake)
{
    if (wake == NULL) return;
    const int64_t wake_deadline_us = (int64_t)wake->heartbeat.captured_monotonic_us +
        (int64_t)GATEWAY_COMMAND_WAKE_BUDGET_MS * 1000;
    tecla_wire_v3_header_t heartbeat_header = {0};
    tecla_wire_v3_message_t heartbeat_message = {0};
    if (tecla_wire_v3_decode_typed(wake->heartbeat.frame,
            wake->heartbeat.frame_len, &heartbeat_header, &heartbeat_message) !=
            TECLA_WIRE_V3_OK || heartbeat_header.type != TECLA_WIRE_V3_HEARTBEAT)
        return;

    if (gateway_command_wake_has_cached_response(wake, &heartbeat_header)) {
        (void)gateway_command_finish_management_wake(wake, wake->decision_reason);
        return;
    }

    tecla_gateway_command_t command = {0};
    if (!gateway_command_peek_for_node(heartbeat_header.firmware_node_id,
                                       &command)) {
        (void)gateway_command_finish_management_wake(wake, wake->decision_reason);
        return;
    }

    if (command.state == TECLA_GATEWAY_CMD_APPLIED ||
        command.state == TECLA_GATEWAY_CMD_REJECTED) {
        (void)gateway_command_api_report_result(&command);
        (void)gateway_command_finish_management_wake(wake, wake->decision_reason);
        return;
    }

    uint8_t management_reason = TECLA_WIRE_V3_REASON_COMMAND_PENDING;
    if (command.state == TECLA_GATEWAY_CMD_NO_CONFIRMATION_UNKNOWN ||
        command.state == TECLA_GATEWAY_CMD_UNKNOWN_CONFIRMED) {
        if (gateway_command_api_available()) {
            gateway_command_remote_status_t unknown_status = {0};
            if (gateway_command_api_get_status(&command, &unknown_status) == ESP_OK) {
                const esp_err_t terminal_err =
                    gateway_command_reconcile_terminal_status(&command,
                                                               &unknown_status);
                if (terminal_err == ESP_ERR_INVALID_STATE &&
                    strcmp(unknown_status.estado, "SIN_CONFIRMACION") == 0 &&
                    strcmp(unknown_status.result_status, "UNKNOWN") == 0 &&
                    command.state == TECLA_GATEWAY_CMD_NO_CONFIRMATION_UNKNOWN) {
                    (void)gateway_command_api_report_unknown(&command,
                                                              &unknown_status);
                }
            }
        }
        (void)gateway_command_finish_management_wake(wake, management_reason);
        return;
    }
    if ((command.state != TECLA_GATEWAY_CMD_RECEIVED_GATEWAY &&
         command.state != TECLA_GATEWAY_CMD_WAITING_NODE_ACK &&
         command.state != TECLA_GATEWAY_CMD_RECEIVED_NODE) ||
        !gateway_command_api_available()) {
        (void)gateway_command_finish_management_wake(wake, management_reason);
        return;
    }

    gateway_command_remote_status_t remote = {0};
    esp_err_t err = gateway_command_api_get_status(&command, &remote);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "No se pudo revalidar orden %lu antes del despertar (%s)",
            (unsigned long)command.queue_sequence, esp_err_to_name(err));
        (void)gateway_command_finish_management_wake(wake, management_reason);
        return;
    }
    if (strcmp(remote.estado, "SIN_CONFIRMACION") == 0 &&
        strcmp(remote.result_status, "UNKNOWN") == 0) {
        (void)gateway_command_api_report_unknown(&command, &remote);
        (void)gateway_command_finish_management_wake(wake, management_reason);
        return;
    }
    if (strcmp(remote.estado, "APLICADO_NODO") == 0 ||
        strcmp(remote.estado, "RECHAZADO_NODO") == 0) {
        const esp_err_t reconcile_err =
            gateway_command_reconcile_terminal_status(&command, &remote);
        if (reconcile_err != ESP_OK)
            ESP_LOGW(TAG, "El resultado central de orden %lu no coincide con NVS (%s)",
                (unsigned long)command.queue_sequence,
                esp_err_to_name(reconcile_err));
        (void)gateway_command_finish_management_wake(wake, wake->decision_reason);
        return;
    }
    if (!remote.assignment_active || remote.ttl_remaining_seconds == 0U ||
        (strcmp(remote.estado, "RECIBIDO_GATEWAY") != 0 &&
         strcmp(remote.estado, "RECIBIDO_NODO") != 0)) {
        ESP_LOGW(TAG, "Orden %lu no está asignada/vigente para transmitir (%s)",
            (unsigned long)command.queue_sequence, remote.estado);
        (void)gateway_command_finish_management_wake(wake, management_reason);
        return;
    }

    if (command.state == TECLA_GATEWAY_CMD_RECEIVED_NODE ||
        command.state == TECLA_GATEWAY_CMD_WAITING_NODE_ACK) {
        const esp_err_t retry = tecla_gateway_command_queue_mark_retry(
            command.queue_sequence);
        if (retry != ESP_OK) {
            ESP_LOGW(TAG, "No se puede revalidar orden local %lu (%s)",
                (unsigned long)command.queue_sequence, esp_err_to_name(retry));
            (void)gateway_command_finish_management_wake(wake, management_reason);
            return;
        }
        if (tecla_gateway_command_queue_peek(&command) != ESP_OK ||
            command.state != TECLA_GATEWAY_CMD_RECEIVED_GATEWAY) {
            (void)gateway_command_finish_management_wake(wake, management_reason);
            return;
        }
    }

    uint8_t lease_id[TECLA_GATEWAY_COMMAND_ID_BYTES] = {0U};
    uint32_t lease_seconds = 0U;
    if (!api_command_delivery_lease(&command, lease_id, &lease_seconds)) {
        (void)gateway_command_finish_management_wake(wake, management_reason);
        return;
    }
    if (esp_timer_get_time() >= wake_deadline_us) {
        ESP_LOGW(TAG, "Lease obtenido demasiado tarde para el nodo %lu; no se transmitirá",
            (unsigned long)heartbeat_header.firmware_node_id);
        (void)gateway_command_finish_management_wake(wake, management_reason);
        return;
    }

    tecla_gateway_dispatch_authorization_t authorization = {0};
    const uint64_t dispatch_started_ms =
        (uint64_t)esp_timer_get_time() / 1000U;
    if (!api_command_dispatch_authorization(&command, lease_id,
            dispatch_started_ms, &authorization)) {
        (void)gateway_command_finish_management_wake(wake, management_reason);
        return;
    }
    const uint64_t authorized_at_ms = (uint64_t)esp_timer_get_time() / 1000U;
    if (authorized_at_ms >= (uint64_t)(wake_deadline_us / 1000)) {
        ESP_LOGW(TAG, "Autorización HTTP llegó fuera de la ventana del nodo; no se enviará");
        (void)gateway_command_finish_management_wake(wake, management_reason);
        return;
    }
    err = tecla_gateway_command_queue_mark_dispatch_authorized(
        command.queue_sequence, &authorization, authorized_at_ms);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Lease de la orden %lu no se pudo persistir; no se transmite (%s)",
            (unsigned long)command.queue_sequence, esp_err_to_name(err));
        (void)gateway_command_finish_management_wake(wake, management_reason);
        return;
    }

    uint8_t command_frame[TECLA_WIRE_V3_MAX_FRAME_SIZE];
    size_t command_frame_length = 0U;
    if (!tecla_gateway_command_wire_config_frame(&command,
            heartbeat_header.boot_id, heartbeat_header.seq, command_frame,
            sizeof(command_frame), &command_frame_length)) {
        (void)tecla_gateway_command_queue_mark_retry(command.queue_sequence);
        ESP_LOGE(TAG, "No se pudo reconstruir la orden wire v3 correlacionada; no se transmite");
        (void)gateway_command_finish_management_wake(wake, management_reason);
        return;
    }
    if (esp_timer_get_time() >= wake_deadline_us ||
        (uint64_t)esp_timer_get_time() / 1000U >= authorization.deadline_monotonic_ms) {
        (void)tecla_gateway_command_queue_mark_retry(command.queue_sequence);
        (void)gateway_command_finish_management_wake(wake, management_reason);
        return;
    }
    if (tecla_gateway_espnow_tx_send_and_wait(wake->heartbeat.source_mac, command_frame,
                             command_frame_length) != ESP_OK) {
        (void)tecla_gateway_command_queue_mark_retry(command.queue_sequence);
        ESP_LOGW(TAG, "Falló el envío ESP-NOW de orden %lu; se revalidará otro despertar",
            (unsigned long)command.queue_sequence);
        (void)gateway_command_finish_management_wake(wake, management_reason);
        return;
    }
    ESP_LOGI(TAG, "Orden %lu transmitida una vez al nodo %lu bajo lease vigente; esperando ACK de aplicación",
        (unsigned long)command.queue_sequence,
        (unsigned long)command.firmware_node_id);

    gateway_command_wait_for_node_result(&command, wake_deadline_us);
    (void)gateway_command_finish_management_wake(wake, management_reason);
}

static void gateway_command_radio_task(void *arg)
{
    (void)arg;
    gateway_command_wake_t wake;
    for (;;) {
        if (gateway_command_wake_queue == NULL ||
            xQueueReceive(gateway_command_wake_queue, &wake, portMAX_DELAY) != pdTRUE)
            continue;
        gateway_command_handle_wake(&wake);
    }
}

static void gateway_command_service_task(void *arg)
{
    (void)arg;
    TickType_t last_poll = gateway_command_last_poll_tick;
    TickType_t last_report = 0U;
    for (;;) {
        const TickType_t now = xTaskGetTickCount();
        if (gateway_command_api_available()) {
            if (last_poll == 0U ||
                (TickType_t)(now - last_poll) >= pdMS_TO_TICKS(GATEWAY_COMMAND_POLL_MS)) {
                const esp_err_t poll_err = gateway_command_api_poll_pending();
                if (poll_err != ESP_OK && poll_err != ESP_ERR_NOT_SUPPORTED)
                    ESP_LOGW(TAG, "No se pudo consultar órdenes pendientes (%s); se reintentará",
                        esp_err_to_name(poll_err));
                last_poll = xTaskGetTickCount();
            }
            const TickType_t report_now = xTaskGetTickCount();
            if (last_report == 0U ||
                (TickType_t)(report_now - last_report) >=
                    pdMS_TO_TICKS(GATEWAY_COMMAND_REPORT_RETRY_MS)) {
                (void)gateway_command_report_queue();
                last_report = xTaskGetTickCount();
            }
        }
        vTaskDelay(pdMS_TO_TICKS(250U));
    }
}

static void guardar_heartbeat_pendiente(
    const tecla_wire_v3_header_t *header,
    const tecla_wire_v3_heartbeat_t *heartbeat,
    uint64_t captured_monotonic_us)
{
    if (header == NULL || heartbeat == NULL || gateway_presence_mutex == NULL ||
        xSemaphoreTake(gateway_presence_mutex, pdMS_TO_TICKS(100U)) != pdTRUE)
        return;

    size_t target = TECLA_WIRE_V3_MAX_BINDINGS;
    size_t oldest = 0U;
    for (size_t i = 0U; i < TECLA_WIRE_V3_MAX_BINDINGS; ++i) {
        gateway_node_presence_report_t *report = &gateway_node_presence_reports[i];
        if (report->valid &&
            report->header.firmware_node_id == header->firmware_node_id) {
            target = i;
            break;
        }
        if (!report->valid && target == TECLA_WIRE_V3_MAX_BINDINGS) target = i;
        if (gateway_node_presence_reports[i].captured_monotonic_us <
                gateway_node_presence_reports[oldest].captured_monotonic_us)
            oldest = i;
    }
    if (target == TECLA_WIRE_V3_MAX_BINDINGS) target = oldest;

    gateway_node_presence_report_t *report = &gateway_node_presence_reports[target];
    report->valid = true;
    report->pending = true;
    report->generation++;
    if (report->generation == 0U) report->generation = 1U;
    report->captured_monotonic_us = captured_monotonic_us;
    report->header = *header;
    report->heartbeat = *heartbeat;
    xSemaphoreGive(gateway_presence_mutex);
}

static void procesar_v3_gateway(void *arg)
{
    (void)arg;
    gateway_v3_rx_item_t item;
    for (;;) {
        if (xQueueReceive(gateway_v3_rx_queue, &item, portMAX_DELAY) != pdTRUE) continue;
        /* Identidad por MAC: la MAC de radio identifica la placa. Si está en el
         * manifiesto, el ID de la trama se reemplaza por el ID vinculado, aunque
         * la placa tenga guardado otro (placa de reemplazo o sin ID grabado). El
         * nodo adopta ese ID al recibir la respuesta del gateway. */
        bool mac_vinculada = false;
        uint32_t id_vinculado = 0U;
        uint32_t id_reportado = 0U;
        if (gateway_v3_mutex != NULL &&
            xSemaphoreTake(gateway_v3_mutex, portMAX_DELAY) == pdTRUE) {
            mac_vinculada = tecla_wire_v3_gateway_resolve_by_mac(&gateway_v3_dispatch,
                item.source_mac, item.frame, item.frame_len, &id_vinculado, &id_reportado);
            xSemaphoreGive(gateway_v3_mutex);
        }
        // Placa con MAC fuera del manifiesto: se lista en la página local
        // ("Placas sin registrar") aunque no haya internet.
        if (!mac_vinculada && gateway_v3_mutex != NULL &&
            item.frame_len >= TECLA_WIRE_V3_HEADER_SIZE)
            tecla_gateway_local_server_record_unregistered(item.source_mac,
                id_reportado, item.rssi_dbm, item.captured_monotonic_us);
        if (mac_vinculada && id_vinculado != id_reportado) {
            ESP_LOGI(TAG, "MAC " MACSTR " reporta ID %lu; el manifiesto la vincula al ID %lu y se usa ese",
                     MAC2STR(item.source_mac), (unsigned long)id_reportado,
                     (unsigned long)id_vinculado);
        }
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
            /* Con identidad por MAC, toda placa cuya MAC no está en el manifiesto
             * es candidata, aunque su ID guardado coincida con el de otro nodo. */
            const bool candidate_id_is_unbound = !mac_vinculada;
            if (gateway_v3_mutex != NULL &&
                xSemaphoreTake(gateway_v3_mutex, portMAX_DELAY) == pdTRUE) {
                result = tecla_wire_v3_gateway_observe_capabilities(
                    &gateway_v3_dispatch, item.source_mac, item.frame,
                    item.frame_len, &cap_header, &capabilities);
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
                const gateway_candidate_pending_result_t pending_result =
                    gateway_candidate_pending_reserve(&candidate);
                if (pending_result == GATEWAY_CANDIDATE_PENDING_RESERVED) {
                    if (gateway_candidate_queue != NULL &&
                        xQueueSend(gateway_candidate_queue, &candidate, 0U) == pdTRUE) {
                        ESP_LOGI(TAG, "Nodo candidato observado (sin vincular): ID técnico %lu; requiere confirmación en la plataforma",
                            (unsigned long)candidate.firmware_node_id);
                    } else {
                        gateway_candidate_pending_release(&candidate);
                        ESP_LOGW(TAG, "No se pudo encolar candidato ID %lu; se requiere otro anuncio del nodo",
                            (unsigned long)candidate.firmware_node_id);
                    }
                } else if (pending_result != GATEWAY_CANDIDATE_PENDING_DUPLICATE) {
                    ESP_LOGW(TAG, "No se reservó candidato ID %lu; estado de cola %u",
                        (unsigned long)candidate.firmware_node_id, (unsigned)pending_result);
                }
            } else if (result == TECLA_WIRE_V3_DISPATCH_UNAUTHORIZED) {
                ESP_LOGW(TAG, "Anuncio del ID %lu llegó desde una MAC distinta a la vinculada; no se crea candidato automático",
                    (unsigned long)typed_header.firmware_node_id);
            }
        } else if (received.header.type == TECLA_WIRE_V3_HEARTBEAT) {
            uint8_t decision_reason =
                tecla_gateway_local_server_sample_decision_reason(
                typed_header.firmware_node_id, typed_message.heartbeat.effective_mode,
                typed_message.heartbeat.battery_percent,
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
                    }
                }
                xSemaphoreGive(gateway_v3_mutex);
            }
            if (!heartbeat_authorized) {
                ESP_LOGW(TAG, "Heartbeat v3 no autorizado para ID %lu y MAC de origen; no se envía configuración",
                         (unsigned long)typed_header.firmware_node_id);
                continue;
            }
            guardar_heartbeat_pendiente(&typed_header,
                &typed_message.heartbeat, item.captured_monotonic_us);
            const esp_err_t battery_record_err =
                tecla_gateway_local_server_record_battery_report(
                    typed_header.firmware_node_id, typed_header.boot_id,
                    typed_header.seq,
                    typed_message.heartbeat.battery_millivolts,
                    typed_message.heartbeat.battery_percent,
                    item.captured_monotonic_us);
            if (battery_record_err != ESP_OK &&
                battery_record_err != ESP_ERR_INVALID_STATE &&
                battery_record_err != ESP_ERR_NOT_FOUND)
                ESP_LOGW(TAG, "Batería local del nodo %lu no se actualizó (%s)",
                    (unsigned long)typed_header.firmware_node_id,
                    esp_err_to_name(battery_record_err));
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
            const uint32_t next_wake_seconds = gateway_next_wake_interval_seconds(
                &manifest_config, manifest_config.effective_mode,
                typed_message.heartbeat.battery_percent,
                tecla_gateway_local_server_node_has_fixed_power(
                    typed_header.firmware_node_id));
            tecla_gateway_command_t pending_command = {0};
            if (gateway_command_worker_task != NULL &&
                gateway_command_wake_queue != NULL &&
                gateway_command_api_available() &&
                gateway_command_peek_for_node(typed_header.firmware_node_id,
                                               &pending_command) &&
                pending_command.state != TECLA_GATEWAY_CMD_APPLIED &&
                pending_command.state != TECLA_GATEWAY_CMD_REJECTED) {
                gateway_command_wake_t wake = {0};
                wake.heartbeat = item;
                wake.decision_reason = decision_reason;
                wake.next_wake_interval_seconds = next_wake_seconds;
                if (xQueueSend(gateway_command_wake_queue, &wake, 0U) == pdTRUE) {
                    ESP_LOGI(TAG, "Heartbeat del nodo %lu reservado para revalidar y atender orden %lu dentro de la ventana de escucha",
                        (unsigned long)typed_header.firmware_node_id,
                        (unsigned long)pending_command.queue_sequence);
                    continue;
                }
                ESP_LOGW(TAG, "Cola de rendezvous de órdenes llena; se responderá con la política normal del nodo %lu",
                    (unsigned long)typed_header.firmware_node_id);
            }
            // Da primero a una orden pendiente su ventana de gestión. La tarea
            // de órdenes responde a este heartbeat tras dispatch y ACK.
            if (gateway_v3_mutex != NULL &&
                xSemaphoreTake(gateway_v3_mutex, portMAX_DELAY) == pdTRUE) {
                led_expire_if_needed();
                result = tecla_wire_v3_gateway_dispatch_management(
                    &gateway_v3_dispatch, item.source_mac, item.frame,
                    item.frame_len, decision_reason, next_wake_seconds,
                    &response_action,
                    &response_reason, enviar_ack_v3, NULL);
                xSemaphoreGive(gateway_v3_mutex);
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
                ESP_LOGI(TAG, "Gateway respondió al nodo %lu despierto: %s; próximo despertar en %lu s por %s (seq %lu)",
                    (unsigned long)typed_header.firmware_node_id,
                    request_sample ? "solicitar lectura" : "no medir",
                    (unsigned long)next_wake_seconds,
                    tecla_gateway_local_server_node_has_fixed_power(
                        typed_header.firmware_node_id) ? "corriente directa"
                        : typed_message.heartbeat.battery_percent <= 100U
                            ? "nivel de batería" : "sin batería válida",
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
                if (result == TECLA_WIRE_V3_DISPATCH_ACCEPTED ||
                    result == TECLA_WIRE_V3_DISPATCH_DUPLICATE ||
                    result == TECLA_WIRE_V3_DISPATCH_CACHE_FULL ||
                    result == TECLA_WIRE_V3_DISPATCH_ACK_TX_FAILED) {
                    cache_local_maintenance_frame_locked(&item, &typed_header,
                                                         &typed_message.telemetry);
                }
                xSemaphoreGive(gateway_v3_mutex);
            }
            const bool local_diagnostic_candidate =
                result == TECLA_WIRE_V3_DISPATCH_ACCEPTED ||
                result == TECLA_WIRE_V3_DISPATCH_ACK_TX_FAILED;
            tecla_gateway_local_average_filter_t average_filter = {0};
            if (local_diagnostic_candidate) {
                const esp_err_t filter_err =
                    tecla_gateway_local_server_prepare_average_filter(
                        typed_header.firmware_node_id, &average_filter);
                if (filter_err != ESP_OK) {
// Sin filtro de inventario válido, rechaza la consulta.
                    average_filter.firmware_node_id = typed_header.firmware_node_id;
                    average_filter.pair_count = 0U;
                }
            }
            if (local_diagnostic_candidate ||
                result == TECLA_WIRE_V3_DISPATCH_DUPLICATE) {
                registrar_rssi_v3(&item, typed_header.firmware_node_id);
                if (local_diagnostic_candidate && gateway_diagnostics_mutex != NULL &&
                    xSemaphoreTake(gateway_diagnostics_mutex, portMAX_DELAY) == pdTRUE) {
                    const tecla_gateway_average_status_t average_status =
                        tecla_gateway_reading_average_record_frame_filtered(
                            &gateway_average_cache, item.frame, item.frame_len,
                            item.captured_monotonic_us, average_manifest_filter,
                            &average_filter);
                    xSemaphoreGive(gateway_diagnostics_mutex);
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
        actualizar_metricas_cola_v3_local();
    }
}
#endif

static esp_err_t agregar_peer(const uint8_t mac[ESP_NOW_ETH_ALEN])
{
    if (!mac_configurada(mac)) return ESP_OK;
    esp_now_peer_info_t peer = {0};
    memcpy(peer.peer_addr, mac, ESP_NOW_ETH_ALEN);
// Canal 0 usa el canal actual, que en modo AP+STA sigue al router.
    peer.channel = 0U;
    peer.ifidx = WIFI_IF_STA;
    peer.encrypt = false;
    if (esp_now_is_peer_exist(mac)) return ESP_OK;
    return esp_now_add_peer(&peer);
}

#if defined(CONFIG_TECLA_GATEWAY_ESPNOW_NODES_ENABLE) && CONFIG_TECLA_GATEWAY_ESPNOW_NODES_ENABLE
static bool snapshot_contiene_mac(const tecla_gateway_registry_snapshot_t *snapshot,
                                  const uint8_t mac[ESP_NOW_ETH_ALEN])
{
    if (snapshot == NULL || mac == NULL ||
        snapshot->node_count > TECLA_GATEWAY_REGISTRY_MAX_NODES) return false;
    for (uint8_t i = 0U; i < snapshot->node_count; ++i)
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

// Conserva los mapeos anteriores hasta que la tarea procese las tramas recibidas.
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
    ESP_LOGI(TAG, "Manifiesto: etapa 1, validando snapshot y revisiones");
    if (snapshot == NULL || telemetry_manifest == NULL || local_nodes == NULL ||
        !telemetry_manifest->valid ||
        telemetry_manifest->node_count != snapshot->node_count ||
        memcmp(telemetry_manifest->manifest_revision, snapshot->manifest_revision, 32U) != 0 ||
        memcmp(telemetry_manifest->assignment_revision, snapshot->assignment_revision, 32U) != 0 ||
        tecla_gateway_registry_validate(snapshot) != TECLA_GATEWAY_REGISTRY_OK)
        return ESP_ERR_INVALID_ARG;
    ESP_LOGI(TAG, "Manifiesto: etapa 2, validacion correcta");
    if (!make_manifest_cache((uint32_t)TECLA_GATEWAY_SQL_ID, snapshot,
            telemetry_manifest, local_nodes, &gateway_manifest_cache_staging))
        return ESP_ERR_INVALID_ARG;
    ESP_LOGI(TAG, "Manifiesto: etapa 3, cache local construida");
    if (gateway_v3_mutex == NULL || xSemaphoreTake(gateway_v3_mutex, pdMS_TO_TICKS(250)) != pdTRUE)
        return ESP_ERR_TIMEOUT;
    ESP_LOGI(TAG, "Manifiesto: etapa 4, mutex obtenido");
    const bool same_registry = gateway_registry_snapshot_found &&
        tecla_gateway_registry_equal(&gateway_registry_snapshot, snapshot);
    const bool same_mapping = gateway_telemetry_current_manifest_slot >= 0 &&
        map_hash_equal(&gateway_telemetry_manifest_history[
            gateway_telemetry_current_manifest_slot], telemetry_manifest);
    if (same_registry && same_mapping) {
        bool cached_mapping_changed = false;
        if (!tecla_gateway_telemetry_manifest_refresh_same_revision(
                &gateway_telemetry_manifest_history[
                    gateway_telemetry_current_manifest_slot],
                telemetry_manifest, &cached_mapping_changed)) {
            xSemaphoreGive(gateway_v3_mutex);
            return ESP_ERR_INVALID_STATE;
        }
        if (cached_mapping_changed) {
            const esp_err_t cache_err = tecla_gateway_manifest_cache_nvs_save(
                (uint32_t)TECLA_GATEWAY_SQL_ID, &gateway_manifest_cache_staging);
            if (cache_err != ESP_OK)
                ESP_LOGW(TAG, "No se pudo actualizar en NVS el mapa reparado (%s)",
                    esp_err_to_name(cache_err));
            else
                ESP_LOGI(TAG, "Mapa local reparado con el manifiesto vigente; copia guardada en NVS");
        }
        memcpy(gateway_manifest_local_nodes, local_nodes,
            sizeof(gateway_manifest_local_nodes));
        xSemaphoreGive(gateway_v3_mutex);
        actualizar_inventario_manifest_local(local_nodes, snapshot->node_count);
// No reescribe la memoria si los hashes no cambiaron.
        return actualizar_registro_pagina_local(TECLA_LOCAL_REGISTRY_API_CURRENT);
    }
    ESP_LOGI(TAG, "Manifiesto: etapa 5, revisando espacio de historial");
    const int available_slot = select_manifest_history_slot(telemetry_manifest);
    if (available_slot < 0) {
        xSemaphoreGive(gateway_v3_mutex);
        ESP_LOGW(TAG, "No se reemplaza el manifiesto: hay tramas pendientes ligadas a revisiones anteriores");
        return ESP_ERR_NO_MEM;
    }

    tecla_gateway_registry_snapshot_t previous = {0};
    if (gateway_registry_snapshot_found && !gateway_registry_snapshot_invalid &&
        gateway_registry_snapshot.node_count <= TECLA_GATEWAY_REGISTRY_MAX_NODES &&
        tecla_gateway_registry_validate(&gateway_registry_snapshot) ==
            TECLA_GATEWAY_REGISTRY_OK) {
        previous = gateway_registry_snapshot;
    } else if (!gateway_registry_snapshot_found &&
        !gateway_registry_snapshot_invalid &&
        TECLA_GATEWAY_V3_BINDING_COUNT <= TECLA_GATEWAY_REGISTRY_MAX_NODES) {
        previous.node_count = (uint8_t)TECLA_GATEWAY_V3_BINDING_COUNT;
        if (previous.node_count != 0U)
            memcpy(previous.nodes, gateway_v3_bindings,
                   (size_t)previous.node_count * sizeof(previous.nodes[0]));
    }
    xSemaphoreGive(gateway_v3_mutex);
    ESP_LOGI(TAG, "Manifiesto: etapa 6, mutex liberado; vinculando peers");

    ESP_LOGI(TAG, "Manifiesto: registrando %u peers del inventario vigente",
        (unsigned)snapshot->node_count);
    for (uint8_t i = 0U; i < snapshot->node_count; ++i) {
        const uint8_t *manifest_mac = snapshot->nodes[i].mac;
        const bool static_peer =
            (mac_configurada(node2_mac) &&
             memcmp(manifest_mac, node2_mac, ESP_NOW_ETH_ALEN) == 0) ||
            (mac_configurada(node4_mac) &&
             memcmp(manifest_mac, node4_mac, ESP_NOW_ETH_ALEN) == 0);
        if (static_peer) {
            ESP_LOGI(TAG, "Manifiesto: peer %u ya está configurado localmente",
                (unsigned)(i + 1U));
            continue;
        }
        ESP_LOGI(TAG, "Manifiesto: preparando peer %u de %u",
            (unsigned)(i + 1U), (unsigned)snapshot->node_count);
        const esp_err_t peer_err = agregar_peer(manifest_mac);
        if (peer_err != ESP_OK) {
            ESP_LOGW(TAG, "No se pudo registrar peer %u (%s)",
                (unsigned)i, esp_err_to_name(peer_err));
            return peer_err;
        }
        ESP_LOGI(TAG, "Manifiesto: peer %u listo", (unsigned)(i + 1U));
    }

    ESP_LOGI(TAG, "Manifiesto: etapa 7, peers listos; guardando copia en NVS");
    esp_err_t err = tecla_gateway_manifest_cache_nvs_save(
        (uint32_t)TECLA_GATEWAY_SQL_ID, &gateway_manifest_cache_staging);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "No se aplicó el manifiesto: no se pudo guardar la copia local completa (%s)",
                 esp_err_to_name(err));
        return err;
    }
    ESP_LOGI(TAG, "Copia completa del manifiesto guardada en NVS");

    ESP_LOGI(TAG, "Manifiesto: etapa 8, cache NVS guardada; actualizando registro");
    const esp_err_t registry_err = tecla_gateway_registry_nvs_save(snapshot);
    if (registry_err != ESP_OK)
        ESP_LOGW(TAG, "La copia LKG completa quedó guardada; no se pudo refrescar el respaldo antiguo de MAC (%s)",
                 esp_err_to_name(registry_err));

    ESP_LOGI(TAG, "Manifiesto: etapa 9, tomando mutex para publicar configuracion");
    if (xSemaphoreTake(gateway_v3_mutex, pdMS_TO_TICKS(250)) != pdTRUE)
        return ESP_ERR_TIMEOUT;
    ESP_LOGI(TAG, "Manifiesto: etapa 10, mutex recuperado");
    const int map_slot = select_manifest_history_slot(telemetry_manifest);
    if (map_slot < 0) {
        xSemaphoreGive(gateway_v3_mutex);
        ESP_LOGW(TAG, "No se aplica el manifiesto: aparecieron tramas pendientes ligadas a revisiones anteriores");
        return ESP_ERR_NO_MEM;
    }

    ESP_LOGI(TAG, "Manifiesto: etapa 11, actualizando enlaces de radio");
    const tecla_wire_v3_dispatch_status_t dispatch_status =
        tecla_wire_v3_gateway_dispatch_set_bindings(&gateway_v3_dispatch,
            snapshot->nodes, snapshot->node_count);
    if (dispatch_status != TECLA_WIRE_V3_DISPATCH_ACCEPTED) {
        xSemaphoreGive(gateway_v3_mutex);
        return ESP_ERR_INVALID_STATE;
    }
    ESP_LOGI(TAG, "Manifiesto: etapa 12, enlaces de radio actualizados");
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
    ESP_LOGI(TAG, "Manifiesto: etapa 13, configuracion activa en RAM");
    const esp_err_t local_err = actualizar_registro_pagina_local(
        TECLA_LOCAL_REGISTRY_API_CURRENT);
    if (local_err != ESP_OK) ESP_LOGW(TAG, "No se actualizó registro de la página local (%s)", esp_err_to_name(local_err));
    actualizar_inventario_manifest_local(local_nodes, snapshot->node_count);

    if (revisions_changed) {
// Si cambia el mapeo, no mezcles las muestras con promedios anteriores.
        tecla_gateway_local_server_clear_node_reports();
        if (gateway_diagnostics_mutex != NULL &&
            xSemaphoreTake(gateway_diagnostics_mutex, pdMS_TO_TICKS(250)) == pdTRUE) {
            tecla_gateway_reading_average_init(&gateway_average_cache);
            xSemaphoreGive(gateway_diagnostics_mutex);
        } else {
            ESP_LOGW(TAG, "No se pudo limpiar el promedio local tras cambiar el manifiesto");
        }
    }

    for (uint8_t i = 0U; i < previous.node_count; ++i) {
        const uint8_t *old_mac = previous.nodes[i].mac;
        if (snapshot_contiene_mac(snapshot, old_mac) ||
            (mac_configurada(node2_mac) && memcmp(old_mac, node2_mac, ESP_NOW_ETH_ALEN) == 0) ||
            (mac_configurada(node4_mac) && memcmp(old_mac, node4_mac, ESP_NOW_ETH_ALEN) == 0)) continue;
        (void)esp_now_del_peer(old_mac);
    }
    ESP_LOGI(TAG, "Manifiesto aplicado: %u nodos vinculados; revisiones hash actualizadas",
             (unsigned)snapshot->node_count);
    return ESP_OK;
}

static esp_err_t reportar_confirmacion_manifest_api(
    const tecla_gateway_telemetry_manifest_t *manifest);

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
    esp_http_client_config_t config = {
        .url = url,
        .method = HTTP_METHOD_GET,
        .timeout_ms = HTTP_TIMEOUT_MS,
        .event_handler = recibir_manifest_http,
        .user_data = &response,
    };
    esp_http_client_handle_t client = gateway_http_client_init(&config);
    if (client == NULL) {
        free(response.body);
        ESP_LOGW(TAG, "No se inició GET del manifiesto: hora SNTP o bloqueo HTTPS no disponible");
        return ESP_FAIL;
    }
    esp_http_client_set_header(client, "X-Gateway-Id", gateway_id_header);
    esp_http_client_set_header(client, "X-Gateway-Key", TECLA_GATEWAY_API_KEY);
    int status = 0;
    esp_err_t err = gateway_http_perform(client, &status);
    if (err == ESP_OK && (status != 200 || response.overflow || response.length == 0U))
        err = response.overflow ? ESP_ERR_INVALID_SIZE : ESP_FAIL;
    tecla_gateway_registry_snapshot_t next = {0};
    if (err == ESP_OK && !manifest_to_registry(response.body, response.length,
            &next, &gateway_telemetry_manifest_staging,
            gateway_manifest_local_nodes_staging))
        err = ESP_ERR_INVALID_RESPONSE;
    gateway_http_client_cleanup(client);
    free(response.body);
    if (err == ESP_OK)
        ESP_LOGI(TAG, "Manifiesto remoto validado: %u nodos; se aplicará al gateway",
                 (unsigned)next.node_count);
    if (err == ESP_OK) {
        err = aplicar_manifest_runtime(&next, &gateway_telemetry_manifest_staging,
            gateway_manifest_local_nodes_staging);
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "No se aplicó el manifiesto (HTTP %d, %s); se conserva la última configuración válida",
                status, esp_err_to_name(err));
        } else {
            /* Publish only after the matching manifest is active. Never restore
             * actuator rules from an unverified boot cache. */
            if (xSemaphoreTake(gateway_v3_mutex, pdMS_TO_TICKS(250)) == pdTRUE) {
                if (memcmp(gateway_registry_snapshot.manifest_revision, next.manifest_revision, 32U) == 0) {
                    memset(gateway_v3_dispatch.led_policies, 0, sizeof(gateway_v3_dispatch.led_policies));
                    for (uint8_t i = 0U; i < next.node_count; ++i)
                        for (uint8_t j = 0U; j < gateway_v3_dispatch.binding_count; ++j)
                            if (next.nodes[i].firmware_node_id == gateway_v3_dispatch.bindings[j].firmware_node_id)
                                gateway_v3_dispatch.led_policies[j] = led_staging[i];
                    led_manifest_received_us = esp_timer_get_time();
                }
                xSemaphoreGive(gateway_v3_mutex);
            }
            const esp_err_t ack_err = reportar_confirmacion_manifest_api(
                &gateway_telemetry_manifest_staging);
            if (ack_err != ESP_OK) {
                ESP_LOGW(TAG, "Manifiesto guardado y activo en el gateway, pero falta confirmar recepción al servidor (%s)",
                    esp_err_to_name(ack_err));
                return ESP_FAIL;
            }
            ESP_LOGI(TAG, "Servidor confirmó el acuse del manifiesto guardado y activo en el gateway");
        }
    }
    if (err != ESP_OK && status != 0) ESP_LOGW(TAG,
        "Sincronización de manifiesto no completada (HTTP %d, %s); se conserva la última configuración válida",
        status, esp_err_to_name(err));
    return err;
}

static void sincronizar_manifest_task(void *arg)
{
    (void)arg;
    for (;;) {
        TickType_t next_delay = pdMS_TO_TICKS(GATEWAY_MANIFEST_RETRY_MS);
        if ((xEventGroupGetBits(wifi_events) & WIFI_CONNECTED_BIT) != 0U) {
            ESP_LOGI(TAG, "Iniciando sincronización del manifiesto remoto");
            const esp_err_t err = sincronizar_manifest_api();
            if (err == ESP_OK)
                next_delay = pdMS_TO_TICKS(GATEWAY_MANIFEST_REFRESH_MS);
            if (err != ESP_OK && err != ESP_ERR_INVALID_STATE)
                ESP_LOGW(TAG, "Sincronización de manifiesto terminó con %s",
                    esp_err_to_name(err));
            if (err == ESP_ERR_INVALID_STATE &&
                (TECLA_GATEWAY_SQL_ID == 0U || TECLA_GATEWAY_API_KEY[0] == '\0')) {
                ESP_LOGW(TAG, "Manifiesto remoto desactivado: falta gateway SQL ID o clave local de API");
                vTaskDelay(pdMS_TO_TICKS(GATEWAY_MANIFEST_REFRESH_MS));
                continue;
            }
        }
        vTaskDelay(next_delay);
    }
}

static bool gateway_bytes_are_zero(const uint8_t *bytes, size_t length)
{
    if (bytes == NULL) return true;
    uint8_t combined = 0U;
    for (size_t i = 0U; i < length; ++i) combined |= bytes[i];
    return combined == 0U;
}

static void gateway_hash_to_text(const uint8_t hash[32], char output[65])
{
    static const char digits[] = "0123456789abcdef";
    for (size_t i = 0U; i < 32U; ++i) {
        output[i * 2U] = digits[hash[i] >> 4];
        output[(i * 2U) + 1U] = digits[hash[i] & 0x0FU];
    }
    output[64] = '\0';
}

static esp_err_t reportar_confirmacion_manifest_api(
    const tecla_gateway_telemetry_manifest_t *manifest)
{
    if (manifest == NULL || !manifest->valid) return ESP_ERR_INVALID_ARG;
    char manifest_revision[65];
    char assignment_revision[65];
    gateway_hash_to_text(manifest->manifest_revision, manifest_revision);
    gateway_hash_to_text(manifest->assignment_revision, assignment_revision);
    cJSON *body = cJSON_CreateObject();
    if (body == NULL) return ESP_ERR_NO_MEM;
    cJSON_AddStringToObject(body, "manifest_revision", manifest_revision);
    cJSON_AddStringToObject(body, "assignment_revision", assignment_revision);
    char *body_text = cJSON_PrintUnformatted(body);
    cJSON_Delete(body);
    if (body_text == NULL) return ESP_ERR_NO_MEM;

    int http_status = 0;
    cJSON *response = NULL;
    const esp_err_t err = gateway_command_http_json(HTTP_METHOD_POST,
        "/gateway/v1/manifest/ack", body_text, &http_status, &response);
    cJSON_free(body_text);
    const cJSON *accepted = response == NULL ? NULL :
        cJSON_GetObjectItemCaseSensitive(response, "accepted");
    const bool confirmed = err == ESP_OK && http_status == 200 &&
        cJSON_IsTrue(accepted);
    cJSON_Delete(response);
    if (!confirmed) {
        ESP_LOGW(TAG, "Acuse de manifiesto rechazado o sin respuesta (HTTP %d, %s)",
            http_status, esp_err_to_name(err));
        return err == ESP_OK ? ESP_ERR_INVALID_RESPONSE : err;
    }
    return ESP_OK;
}

static void gateway_uuid_to_text(const uint8_t uuid[16], char output[37])
{
    (void)snprintf(output, 37U,
        "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x",
        uuid[0], uuid[1], uuid[2], uuid[3], uuid[4], uuid[5], uuid[6], uuid[7],
        uuid[8], uuid[9], uuid[10], uuid[11], uuid[12], uuid[13], uuid[14], uuid[15]);
}

static const char *gateway_mode_to_api(uint8_t mode)
{
    switch (mode) {
    case 1U: return "OPERATIVO";
    case 2U: return "INACTIVO";
    case 3U: return "EN MANTENIMIENTO";
    default: return NULL;
    }
}

static esp_err_t publicar_heartbeat_api(
    const gateway_node_presence_report_t *report, int *status_out)
{
    if (status_out != NULL) *status_out = 0;
    if (TECLA_GATEWAY_SQL_ID == 0U || TECLA_GATEWAY_API_KEY[0] == '\0' ||
        network_settings.api_base_url[0] == '\0') return ESP_ERR_INVALID_STATE;

    char url[TECLA_GATEWAY_API_URL_CAPACITY];
    if (tecla_gateway_api_url_build(network_settings.api_base_url,
            "/gateway/v1/heartbeat", url, sizeof(url)) != TECLA_GATEWAY_URL_OK)
        return ESP_ERR_INVALID_ARG;

    cJSON *root = cJSON_CreateObject();
    cJSON *nodes = cJSON_CreateArray();
    if (root == NULL || nodes == NULL) {
        cJSON_Delete(root);
        cJSON_Delete(nodes);
        return ESP_ERR_NO_MEM;
    }
    cJSON_AddItemToObject(root, "nodes", nodes);
    if (report != NULL && report->valid) {
        const char *mode = gateway_mode_to_api(report->heartbeat.effective_mode);
        cJSON *node = cJSON_CreateObject();
        char boot_id[37];
        if (node == NULL || mode == NULL) {
            cJSON_Delete(node);
            cJSON_Delete(root);
            return ESP_ERR_INVALID_ARG;
        }
        gateway_uuid_to_text(report->header.boot_id, boot_id);
        cJSON_AddNumberToObject(node, "firmware_node_id",
            report->header.firmware_node_id);
        cJSON_AddStringToObject(node, "boot_id", boot_id);
        cJSON_AddNumberToObject(node, "seq", report->header.seq);
        cJSON_AddNumberToObject(node, "command_config_revision_applied",
            report->heartbeat.command_config_revision_applied);
        cJSON_AddStringToObject(node, "effective_mode", mode);
        // Con CORRIENTE_DIRECTA la lectura del ADC de batería no significa nada.
        const bool fixed_power = tecla_gateway_local_server_node_has_fixed_power(
            report->header.firmware_node_id);
        if (fixed_power || report->heartbeat.battery_millivolts == UINT16_MAX)
            cJSON_AddNullToObject(node, "battery_millivolts");
        else
            cJSON_AddNumberToObject(node, "battery_millivolts",
                report->heartbeat.battery_millivolts);
        if (fixed_power || report->heartbeat.battery_percent > 100U)
            cJSON_AddNullToObject(node, "battery_percent");
        else
            cJSON_AddNumberToObject(node, "battery_percent",
                report->heartbeat.battery_percent);

        if (gateway_bytes_are_zero(report->heartbeat.manifest_revision_applied, 32U) &&
            gateway_bytes_are_zero(report->heartbeat.assignment_revision_applied, 32U)) {
            cJSON_AddNullToObject(node, "manifest_revision_applied");
            cJSON_AddNullToObject(node, "assignment_revision_applied");
        } else {
            char manifest_revision[65];
            char assignment_revision[65];
            gateway_hash_to_text(report->heartbeat.manifest_revision_applied,
                manifest_revision);
            gateway_hash_to_text(report->heartbeat.assignment_revision_applied,
                assignment_revision);
            cJSON_AddStringToObject(node, "manifest_revision_applied",
                manifest_revision);
            cJSON_AddStringToObject(node, "assignment_revision_applied",
                assignment_revision);
        }
        if (report->heartbeat.last_command_present &&
            !gateway_bytes_are_zero(report->heartbeat.last_applied_command_id, 16U)) {
            char command_id[37];
            gateway_uuid_to_text(report->heartbeat.last_applied_command_id, command_id);
            cJSON_AddStringToObject(node, "last_applied_command_id", command_id);
        }
        cJSON_AddItemToArray(nodes, node);
    }

    char *body = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    if (body == NULL) return ESP_ERR_NO_MEM;
    char gateway_id_header[16];
    (void)snprintf(gateway_id_header, sizeof(gateway_id_header), "%lu",
        (unsigned long)TECLA_GATEWAY_SQL_ID);
    esp_http_client_config_t config = {
        .url = url,
        .method = HTTP_METHOD_POST,
        .timeout_ms = HTTP_TIMEOUT_MS,
    };
    esp_http_client_handle_t client = gateway_http_client_init(&config);
    if (client == NULL) {
        cJSON_free(body);
        return ESP_FAIL;
    }
    esp_http_client_set_header(client, "Content-Type", "application/json");
    esp_http_client_set_header(client, "X-Gateway-Id", gateway_id_header);
    esp_http_client_set_header(client, "X-Gateway-Key", TECLA_GATEWAY_API_KEY);
    esp_http_client_set_post_field(client, body, (int)strlen(body));
    int status = 0;
    esp_err_t err = gateway_http_perform(client, &status);
    if (status_out != NULL) *status_out = status;
    if (err == ESP_OK && status >= 200 && status < 300) {
        err = ESP_OK;
    } else if (err == ESP_OK && status >= 400 && status < 500) {
        err = ESP_ERR_INVALID_RESPONSE;
    } else if (err == ESP_OK) {
        err = ESP_FAIL;
    }
    gateway_http_client_cleanup(client);
    cJSON_free(body);
    return err;
}

static bool tomar_heartbeat_pendiente(
    gateway_node_presence_report_t *report_out, size_t *slot_out)
{
    if (report_out == NULL || slot_out == NULL || gateway_presence_mutex == NULL ||
        xSemaphoreTake(gateway_presence_mutex, pdMS_TO_TICKS(50U)) != pdTRUE)
        return false;
    bool found = false;
    for (size_t i = 0U; i < TECLA_WIRE_V3_MAX_BINDINGS; ++i) {
        if (!gateway_node_presence_reports[i].pending) continue;
        *report_out = gateway_node_presence_reports[i];
        *slot_out = i;
        found = true;
        break;
    }
    xSemaphoreGive(gateway_presence_mutex);
    return found;
}

static void resolver_heartbeat_pendiente(size_t slot, uint32_t generation)
{
    if (slot >= TECLA_WIRE_V3_MAX_BINDINGS || gateway_presence_mutex == NULL ||
        xSemaphoreTake(gateway_presence_mutex, pdMS_TO_TICKS(50U)) != pdTRUE)
        return;
    if (gateway_node_presence_reports[slot].generation == generation)
        gateway_node_presence_reports[slot].pending = false;
    xSemaphoreGive(gateway_presence_mutex);
}

static void procesar_heartbeats_api_task(void *arg)
{
    (void)arg;
    TickType_t last_gateway_heartbeat = 0U;
    for (;;) {
        if ((xEventGroupGetBits(wifi_events) & WIFI_CONNECTED_BIT) == 0U) {
            vTaskDelay(pdMS_TO_TICKS(GATEWAY_PRESENCE_RETRY_MS));
            continue;
        }

        gateway_node_presence_report_t report = {0};
        size_t slot = TECLA_WIRE_V3_MAX_BINDINGS;
        if (tomar_heartbeat_pendiente(&report, &slot)) {
            int status = 0;
            const esp_err_t err = publicar_heartbeat_api(&report, &status);
            if (err == ESP_OK) {
                resolver_heartbeat_pendiente(slot, report.generation);
                last_gateway_heartbeat = xTaskGetTickCount();
                ESP_LOGI(TAG, "Estado del nodo %lu confirmado por la API (HTTP %d, secuencia %lu)",
                    (unsigned long)report.header.firmware_node_id, status,
                    (unsigned long)report.header.seq);
            } else if (err == ESP_ERR_INVALID_RESPONSE) {
                resolver_heartbeat_pendiente(slot, report.generation);
                ESP_LOGE(TAG, "La API rechazó el estado del nodo %lu (HTTP %d); se volverá a reportar cuando el nodo despierte de nuevo",
                    (unsigned long)report.header.firmware_node_id, status);
            } else {
                ESP_LOGW(TAG, "No se pudo publicar el estado del nodo %lu (HTTP %d, %s); se reintentará",
                    (unsigned long)report.header.firmware_node_id, status,
                    esp_err_to_name(err));
                vTaskDelay(pdMS_TO_TICKS(GATEWAY_PRESENCE_RETRY_MS));
            }
            continue;
        }

        const TickType_t now = xTaskGetTickCount();
        if (last_gateway_heartbeat == 0U ||
            (TickType_t)(now - last_gateway_heartbeat) >=
                pdMS_TO_TICKS(GATEWAY_PRESENCE_HEARTBEAT_MS)) {
            int status = 0;
            const esp_err_t err = publicar_heartbeat_api(NULL, &status);
            if (err == ESP_OK) {
                last_gateway_heartbeat = xTaskGetTickCount();
                ESP_LOGD(TAG, "Presencia del gateway confirmada por la API (HTTP %d)", status);
            } else {
                ESP_LOGW(TAG, "No se pudo actualizar presencia del gateway (HTTP %d, %s)",
                    status, esp_err_to_name(err));
                vTaskDelay(pdMS_TO_TICKS(GATEWAY_PRESENCE_RETRY_MS));
            }
        } else {
            vTaskDelay(pdMS_TO_TICKS(1000U));
        }
    }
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
    actualizar_metricas_cola_v3_local();
}

#if !defined(CONFIG_TECLA_GATEWAY_TEST_FAST_CADENCE_30S) || \
    !CONFIG_TECLA_GATEWAY_TEST_FAST_CADENCE_30S || \
    (defined(CONFIG_TECLA_GATEWAY_TEST_FAST_CADENCE_SEND_API) && \
     CONFIG_TECLA_GATEWAY_TEST_FAST_CADENCE_SEND_API)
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
    cJSON *reason = cJSON_GetObjectItemCaseSensitive((cJSON *)item, "reason");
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
    outcome->reason[0] = '\0';
    if (item_status == TECLA_GATEWAY_ITEM_REJECTED) {
        if (!cJSON_IsString(reason) || reason->valuestring == NULL ||
            reason->valuestring[0] == '\0') return false;
        (void)snprintf(outcome->reason, sizeof(outcome->reason), "%s",
            reason->valuestring);
    }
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
    esp_http_client_config_t config = {
        .url = url,
        .method = HTTP_METHOD_POST,
        .timeout_ms = HTTP_TIMEOUT_MS,
        .event_handler = recibir_manifest_http,
        .user_data = &response,
    };
    esp_http_client_handle_t client = gateway_http_client_init(&config);
    if (client == NULL) {
        free(request_body);
        free(response_body);
        return ESP_FAIL;
    }
    esp_http_client_set_header(client, "Content-Type", "application/json");
    esp_http_client_set_header(client, "X-Gateway-Id", gateway_id_header);
    esp_http_client_set_header(client, "X-Gateway-Key", TECLA_GATEWAY_API_KEY);
    esp_http_client_set_post_field(client, request_body, (int)strlen(request_body));
    int status = 0;
    esp_err_t err = gateway_http_perform(client, &status);
    tecla_gateway_telemetry_item_outcome_t outcomes[
        TECLA_GATEWAY_TELEMETRY_MAX_READINGS] = {0};
    if (err == ESP_OK && (status != 200 && status != 201)) err = ESP_FAIL;
    if (err == ESP_OK && (response.overflow ||
        !telemetry_api_response_complete(response.body, response.length,
            batch, outcomes))) err = ESP_ERR_INVALID_RESPONSE;
    if (err == ESP_OK) {
        for (uint8_t i = 0U; i < batch->reading_count; ++i) {
            if (outcomes[i].status == TECLA_GATEWAY_ITEM_REJECTED)
                ESP_LOGW(TAG, "API rechazó sensor %lu/tipo %lu: %s; respuesta final guardada por API",
                    (unsigned long)outcomes[i].sensor_id,
                    (unsigned long)outcomes[i].tipo_dato_id,
                    outcomes[i].reason[0] != '\0' ? outcomes[i].reason : "sin motivo");
        }
    } else {
        ESP_LOGW(TAG, "POST de telemetría v3 sin confirmación completa (HTTP %d, %s); se conserva la cabeza FIFO en RAM",
            status, esp_err_to_name(err));
    }
    gateway_http_client_cleanup(client);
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

static bool proteger_head_telemetria_v3(
    const tecla_wire_v3_header_t *header, bool in_flight)
{
    if (header == NULL || gateway_v3_mutex == NULL ||
        xSemaphoreTake(gateway_v3_mutex, pdMS_TO_TICKS(250)) != pdTRUE)
        return false;
    const tecla_wire_v3_dispatch_status_t status =
        tecla_wire_v3_gateway_queue_set_head_in_flight(&gateway_v3_dispatch,
            header->firmware_node_id, header->boot_id, header->seq, in_flight);
    xSemaphoreGive(gateway_v3_mutex);
    actualizar_metricas_cola_v3_local();
    return status == TECLA_WIRE_V3_DISPATCH_ACCEPTED;
}
#endif

static void procesar_telemetria_v3_central(void *arg)
{
    (void)arg;
#if defined(CONFIG_TECLA_GATEWAY_TEST_FAST_CADENCE_30S) && CONFIG_TECLA_GATEWAY_TEST_FAST_CADENCE_30S && \
    (!defined(CONFIG_TECLA_GATEWAY_TEST_FAST_CADENCE_SEND_API) || \
     !CONFIG_TECLA_GATEWAY_TEST_FAST_CADENCE_SEND_API)
    ESP_LOGW(TAG, "MODO PRUEBA 30 s local: los reportes no se envían al API");
    for (;;) {
        tecla_wire_v3_buffered_telemetry_t head = {0};
        tecla_wire_v3_header_t header = {0};
        tecla_wire_v3_frame_view_t view = {0};
        tecla_wire_v3_dispatch_status_t status = TECLA_WIRE_V3_DISPATCH_QUEUE_EMPTY;
        if (gateway_v3_mutex != NULL &&
            xSemaphoreTake(gateway_v3_mutex, pdMS_TO_TICKS(250)) == pdTRUE) {
            status = tecla_wire_v3_gateway_queue_peek_head(&gateway_v3_dispatch, &head);
            if (status == TECLA_WIRE_V3_DISPATCH_ACCEPTED &&
                tecla_wire_v3_decode(head.frame, head.frame_len, &view) == TECLA_WIRE_V3_OK)
                header = view.header;
            else if (status == TECLA_WIRE_V3_DISPATCH_ACCEPTED)
                status = TECLA_WIRE_V3_DISPATCH_MALFORMED;
            xSemaphoreGive(gateway_v3_mutex);
        }
        if (status == TECLA_WIRE_V3_DISPATCH_ACCEPTED &&
            header.type == TECLA_WIRE_V3_TELEMETRY) {
            ESP_LOGI(TAG, "Modo de banco: se retira de la cola central la muestra local del nodo %lu seq %lu; no se envía a la API",
                (unsigned long)header.firmware_node_id, (unsigned long)header.seq);
            confirmar_head_telemetria_v3(&header);
        } else {
            vTaskDelay(pdMS_TO_TICKS(100U));
        }
    }
#else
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
        // Nodos de corriente directa: no se envía porcentaje de batería a la API.
        if (tecla_gateway_local_server_node_has_fixed_power(header.firmware_node_id))
            batch.battery_percent = UINT8_MAX;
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
        if (!proteger_head_telemetria_v3(&header, true)) {
            ESP_LOGW(TAG, "La lectura cambió antes de enviarse; se volverá a revisar la cola");
            continue;
        }
        const esp_err_t send_status = enviar_telemetria_v3_api(&batch);
        if (send_status == ESP_OK) {
            ESP_LOGI(TAG, "API resolvió %u lecturas crudas del nodo %lu seq %lu; se libera FIFO local",
                (unsigned)batch.reading_count, (unsigned long)header.firmware_node_id,
                (unsigned long)header.seq);
            confirmar_head_telemetria_v3(&header);
        } else {
            (void)proteger_head_telemetria_v3(&header, false);
            vTaskDelay(pdMS_TO_TICKS(GATEWAY_TELEMETRY_RETRY_MS));
        }
    }
#endif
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
    esp_http_client_config_t config = {
        .url = url,
        .method = HTTP_METHOD_POST,
        .timeout_ms = HTTP_TIMEOUT_MS,
    };
    esp_http_client_handle_t client = gateway_http_client_init(&config);
    if (client == NULL) return ESP_FAIL;
    esp_http_client_set_header(client, "Content-Type", "application/json");
    esp_http_client_set_header(client, "X-Gateway-Id", gateway_id_header);
    esp_http_client_set_header(client, "X-Gateway-Key", TECLA_GATEWAY_API_KEY);
    esp_http_client_set_post_field(client, body, (int)body_length);
    int status = 0;
    esp_err_t err = gateway_http_perform(client, &status);
    if (err == ESP_OK && status != 202)
        err = status >= 400 && status < 500 ? ESP_ERR_INVALID_RESPONSE : ESP_FAIL;
    gateway_http_client_cleanup(client);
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
            gateway_candidate_pending_release(&candidate);
            continue;
        }
        if ((xEventGroupGetBits(wifi_events) & WIFI_CONNECTED_BIT) == 0U) {
            if (xQueueSendToBack(gateway_candidate_queue, &candidate, 0U) != pdTRUE) {
                gateway_candidate_pending_release(&candidate);
                ESP_LOGW(TAG, "Candidato ID %lu descartado: cola llena mientras no hay Wi-Fi",
                         (unsigned long)candidate.firmware_node_id);
            }
            vTaskDelay(pdMS_TO_TICKS(1000U));
            continue;
        }
        const esp_err_t err = publicar_candidato_api(&candidate);
        if (err == ESP_OK) {
            gateway_candidate_pending_release(&candidate);
            ESP_LOGI(TAG, "Candidato ID técnico %lu enviado a la API; no fue asignado automáticamente",
                     (unsigned long)candidate.firmware_node_id);
            continue;
        }
        if (err == ESP_ERR_INVALID_RESPONSE) {
            gateway_candidate_pending_release(&candidate);
            ESP_LOGE(TAG, "API rechazó definitivamente el candidato ID %lu; revisar ruta/contrato/auth",
                     (unsigned long)candidate.firmware_node_id);
            continue;
        }
        if (xQueueSendToBack(gateway_candidate_queue, &candidate, 0U) != pdTRUE) {
            gateway_candidate_pending_release(&candidate);
            ESP_LOGW(TAG, "Candidato ID %lu descartado tras fallo (%s): cola llena",
                     (unsigned long)candidate.firmware_node_id, esp_err_to_name(err));
        } else {
            ESP_LOGW(TAG, "No se reportó candidato ID %lu (%s); se reintentará tras otros candidatos",
                     (unsigned long)candidate.firmware_node_id, esp_err_to_name(err));
        }
        vTaskDelay(pdMS_TO_TICKS(GATEWAY_CANDIDATE_RETRY_MS));
    }
}
#endif

static BaseType_t crear_tarea_gateway(
    TaskFunction_t task, const char *name, uint32_t stack_bytes,
    UBaseType_t priority, TaskHandle_t *task_handle)
{
#if defined(CONFIG_SPIRAM) && CONFIG_SPIRAM && \
    defined(CONFIG_FREERTOS_TASK_CREATE_ALLOW_EXT_MEM) && \
    CONFIG_FREERTOS_TASK_CREATE_ALLOW_EXT_MEM
    if (local_ap_only_mode)
        return xTaskCreateWithCaps(task, name, stack_bytes, NULL, priority,
            task_handle, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
#endif
    return xTaskCreate(task, name, stack_bytes, NULL, priority, task_handle);
}

// NVS desactiva temporalmente la caché de flash; estas tareas necesitan pila interna.
static BaseType_t crear_tarea_gateway_pila_interna(
    TaskFunction_t task, const char *name, uint32_t stack_bytes,
    UBaseType_t priority, TaskHandle_t *task_handle)
{
    return xTaskCreate(task, name, stack_bytes, NULL, priority, task_handle);
}

static esp_err_t iniciar_espnow(void)
{
    telemetry_queue = xQueueCreate(GATEWAY_QUEUE_LENGTH, sizeof(queued_telemetry_t));
    if (telemetry_queue == NULL) return ESP_ERR_NO_MEM;
    esp_err_t espnow_err = esp_now_init();
    if (espnow_err != ESP_OK) return espnow_err;
    espnow_err = tecla_gateway_espnow_tx_start();
    if (espnow_err != ESP_OK) return espnow_err;
#if defined(CONFIG_TECLA_GATEWAY_ESPNOW_NODES_ENABLE) && CONFIG_TECLA_GATEWAY_ESPNOW_NODES_ENABLE
    gateway_v3_mutex = xSemaphoreCreateMutex();
    gateway_presence_mutex = xSemaphoreCreateMutex();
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
        gateway_command_wake_queue = xQueueCreate(
            GATEWAY_COMMAND_WAKE_QUEUE_LENGTH, sizeof(gateway_command_wake_t));
        bool peers_ready = gateway_v3_rx_queue != NULL;
        for (uint8_t i = 0U; peers_ready && i < initial_binding_count; ++i) {
            if (!mac_configurada(initial_bindings[i].mac)) {
                peers_ready = false;
                break;
            }
            const esp_err_t peer_err = agregar_peer(initial_bindings[i].mac);
            if (peer_err != ESP_OK) peers_ready = false;
        }
        if (peers_ready && crear_tarea_gateway(procesar_v3_gateway,
                "gateway_v3_rx", 4096U, 6U, NULL) == pdPASS) {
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
#if defined(CONFIG_TECLA_GATEWAY_TEST_OFFLINE_MANIFEST) && CONFIG_TECLA_GATEWAY_TEST_OFFLINE_MANIFEST
    (void)packet;
    return ESP_ERR_INVALID_STATE;
#else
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
    esp_http_client_config_t config = {
        .url = backend_url,
        .method = HTTP_METHOD_POST,
        .timeout_ms = HTTP_TIMEOUT_MS,
    };
    esp_http_client_handle_t client = gateway_http_client_init(&config);
    if (client == NULL) {
        cJSON_free(body);
        return ESP_FAIL;
    }
    esp_http_client_set_header(client, "Content-Type", "application/json");
    esp_http_client_set_post_field(client, body, (int)strlen(body));
    int status = 0;
    esp_err_t err = gateway_http_perform(client, &status);
    if (err == ESP_OK) {
        if (status < 200 || status >= 300) {
            ESP_LOGW(TAG, "Backend respondió HTTP %d", status);
            err = ESP_FAIL;
        }
    }
    gateway_http_client_cleanup(client);
    cJSON_free(body);
    return err;
#endif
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
    return tecla_gateway_espnow_tx_send_and_wait(queued->source_mac, (const uint8_t *)&ack,
                                sizeof(ack));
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
        uint32_t expected_report_seconds =
            queued.telemetry.intervalo_lectura_s;
        if (expected_report_seconds < 60U || expected_report_seconds > 86400U)
            expected_report_seconds = 600U;
        const uint64_t rssi_stale_after_us =
            tecla_rssi_stale_after_us(expected_report_seconds);
        if (xSemaphoreTake(gateway_diagnostics_mutex, portMAX_DELAY) == pdTRUE) {
            (void)tecla_rssi_monitor_record(&rssi_monitor, id, queued.rssi_dbm,
                                            queued.captured_monotonic_us);
            const bool have_rssi = tecla_rssi_monitor_snapshot(&rssi_monitor, id,
                (uint64_t)esp_timer_get_time(), rssi_stale_after_us, &rssi);
            xSemaphoreGive(gateway_diagnostics_mutex);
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
    const esp_err_t status_led_result = tecla_gateway_status_led_init();
    if (status_led_result != ESP_OK)
        ESP_LOGW(TAG, "Indicador RGB no disponible (%s); el gateway continuará sin LED",
                 esp_err_to_name(status_led_result));
    tecla_gateway_status_led_set_state(TECLA_GATEWAY_LED_BOOTING);
    tecla_rssi_monitor_init(&rssi_monitor);
    ESP_ERROR_CHECK(tecla_gateway_telemetry_cache_init(
        &gateway_local_telemetry_cache,
        GATEWAY_LOCAL_DIAGNOSTIC_RETENTION_US) == TECLA_CACHE_OK
            ? ESP_OK : ESP_ERR_INVALID_STATE);
#if defined(CONFIG_TECLA_GATEWAY_ESPNOW_NODES_ENABLE) && CONFIG_TECLA_GATEWAY_ESPNOW_NODES_ENABLE
    tecla_gateway_reading_average_init(&gateway_average_cache);
#endif
    gateway_diagnostics_mutex = xSemaphoreCreateMutex();
    ESP_ERROR_CHECK(gateway_diagnostics_mutex == NULL ? ESP_ERR_NO_MEM : ESP_OK);
    gateway_https_mutex = xSemaphoreCreateMutex();
    ESP_ERROR_CHECK(gateway_https_mutex == NULL ? ESP_ERR_NO_MEM : ESP_OK);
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
#if defined(CONFIG_TECLA_GATEWAY_TEST_FAST_CADENCE_SEND_API) && CONFIG_TECLA_GATEWAY_TEST_FAST_CADENCE_SEND_API
    if (CONFIG_TECLA_GATEWAY_API_BASE_URL[0] != '\0') {
        (void)snprintf(network_settings.api_base_url,
            sizeof(network_settings.api_base_url), "%s",
            CONFIG_TECLA_GATEWAY_API_BASE_URL);
        ESP_LOGI(TAG, "Prueba rápida: API base tomada de esta compilación");
    }
#endif
#if defined(CONFIG_TECLA_GATEWAY_TEST_USE_COMPILED_WIFI) && CONFIG_TECLA_GATEWAY_TEST_USE_COMPILED_WIFI
    const int compiled_ssid_length = snprintf(network_settings.wifi_ssid,
        sizeof(network_settings.wifi_ssid), "%s", TECLA_GATEWAY_WIFI_SSID);
    const int compiled_password_length = snprintf(network_settings.wifi_password,
        sizeof(network_settings.wifi_password), "%s", TECLA_GATEWAY_WIFI_PASSWORD);
    if (compiled_ssid_length <= 0 ||
        (size_t)compiled_ssid_length >= sizeof(network_settings.wifi_ssid) ||
        compiled_password_length < 8 || compiled_password_length > 63 ||
        (size_t)compiled_password_length >= sizeof(network_settings.wifi_password)) {
        ESP_LOGE(TAG, "Wi-Fi privada de prueba ausente o inválida en gateway_config.local.h");
        ESP_ERROR_CHECK(ESP_ERR_INVALID_ARG);
    }
    ESP_LOGI(TAG, "Prueba rápida: Wi-Fi tomada del header local; NVS no se modifica");
#endif
#if defined(CONFIG_TECLA_GATEWAY_ESPNOW_NODES_ENABLE) && CONFIG_TECLA_GATEWAY_ESPNOW_NODES_ENABLE
    if (TECLA_GATEWAY_SQL_ID == 0U) {
#if defined(CONFIG_TECLA_GATEWAY_TEST_OFFLINE_MANIFEST) && CONFIG_TECLA_GATEWAY_TEST_OFFLINE_MANIFEST
        gateway_registry_snapshot_invalid = false;
        gateway_registry_snapshot_found = false;
        ESP_LOGW(TAG, "Prueba local: se usará el registro temporal compilado; no requiere ID del servidor");
#else
        gateway_registry_snapshot_invalid = true;
        gateway_registry_snapshot_found = false;
        ESP_LOGE(TAG, "No se cargan asignaciones v3 sin un ID SQL de gateway configurado");
#endif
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
// La copia antigua solo sirve para descubrir; no incluye mapeo de sensores.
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
        gateway_command_storage_ready = true;
        ESP_LOGI(TAG, "Cola durable de órdenes: %u pendientes; %u en vuelo recuperadas para reintento",
                 (unsigned)comandos_pendientes, (unsigned)comandos_recuperados);
    } else {
        ESP_LOGE(TAG, "Cola de órdenes no disponible (%s); se conserva NVS y el gateway seguirá solo con telemetría",
                 esp_err_to_name(command_queue_result));
    }
    ESP_ERROR_CHECK(iniciar_wifi());
    const esp_err_t sntp_result = gateway_start_time_sync();
    if (sntp_result != ESP_OK)
        ESP_LOGW(TAG, "No se pudo iniciar SNTP (%s); HTTPS quedará en espera",
                 esp_err_to_name(sntp_result));
#if defined(CONFIG_TECLA_GATEWAY_ESPNOW_NODES_ENABLE) && CONFIG_TECLA_GATEWAY_ESPNOW_NODES_ENABLE
    ESP_ERROR_CHECK(activar_manifiesto_prueba_local());
#endif
    if (sta_credentials_configured) {
        ESP_ERROR_CHECK(xTaskCreate(wifi_recovery_task, "wifi_recovery", 3072,
            NULL, 3, NULL) == pdPASS ? ESP_OK : ESP_ERR_NO_MEM);
    }
    if (xTaskCreate(gateway_ap_reset_button_task, "gw_ap_reset", 3072,
            NULL, 2, NULL) != pdPASS)
        ESP_LOGW(TAG, "No se pudo vigilar el botón BOOT para restablecer el punto de acceso");
#if defined(CONFIG_TECLA_GATEWAY_ESPNOW_NODES_ENABLE) && CONFIG_TECLA_GATEWAY_ESPNOW_NODES_ENABLE
    const bool api_configured = gateway_api_configured();
    if (gateway_command_storage_ready && api_configured &&
        gateway_command_wake_queue != NULL) {
        const esp_err_t pending_err = gateway_command_api_poll_pending();
        if (pending_err != ESP_OK && pending_err != ESP_ERR_NOT_SUPPORTED)
            ESP_LOGW(TAG, "Sondeo inicial de órdenes no completado (%s); se reintentará al iniciar el servicio",
                esp_err_to_name(pending_err));
        gateway_command_last_poll_tick = xTaskGetTickCount();
    }
#endif
    ESP_ERROR_CHECK(iniciar_espnow());
    const uint32_t telemetry_task_stack = local_ap_only_mode ? 4096U : 8192U;
    const BaseType_t telemetry_task_result = crear_tarea_gateway(
        procesar_cola, "procesar_telemetria", telemetry_task_stack, 5U, NULL);
    if (telemetry_task_result == pdPASS && local_ap_only_mode)
        ESP_LOGI(TAG, "Tarea local de telemetría usa pila PSRAM para reservar RAM interna a Wi-Fi");
    ESP_ERROR_CHECK(telemetry_task_result == pdPASS ? ESP_OK : ESP_ERR_NO_MEM);
#if defined(CONFIG_TECLA_GATEWAY_ESPNOW_NODES_ENABLE) && CONFIG_TECLA_GATEWAY_ESPNOW_NODES_ENABLE
    if (gateway_v3_ready) {
        const bool api_configured = gateway_api_configured();
        const bool wifi_connected = wifi_events != NULL &&
            (xEventGroupGetBits(wifi_events) & WIFI_CONNECTED_BIT) != 0U;
        if (api_configured && gateway_command_storage_ready &&
            gateway_command_wake_queue != NULL) {
            ESP_ERROR_CHECK(crear_tarea_gateway_pila_interna(gateway_command_radio_task,
                "gateway_command_radio", 8192U, 5U,
                &gateway_command_worker_task) == pdPASS ? ESP_OK : ESP_ERR_NO_MEM);
            ESP_ERROR_CHECK(crear_tarea_gateway_pila_interna(gateway_command_service_task,
                "gateway_command_api", 8192U, 3U, NULL) == pdPASS
                    ? ESP_OK : ESP_ERR_NO_MEM);
        } else {
            ESP_LOGI(TAG, "Tareas HTTP de órdenes omitidas: API no configurada o falta una cola local");
        }
        if (api_configured && gateway_candidate_queue != NULL) {
            ESP_ERROR_CHECK(crear_tarea_gateway(reportar_candidatos_task,
                "candidate_report", 12288U, 3U, NULL) == pdPASS ? ESP_OK : ESP_ERR_NO_MEM);
        } else {
            ESP_LOGI(TAG, "Reporte HTTP de candidatos omitido; los anuncios recibidos quedan para prueba local");
        }
        if (api_configured) {
            ESP_ERROR_CHECK(crear_tarea_gateway_pila_interna(sincronizar_manifest_task,
                "gateway_manifest", 12288U, 4U, NULL) == pdPASS
                    ? ESP_OK : ESP_ERR_NO_MEM);
            if (gateway_presence_mutex != NULL) {
                ESP_ERROR_CHECK(crear_tarea_gateway(procesar_heartbeats_api_task,
                    "gateway_presence", 6144U, 3U, NULL) == pdPASS
                        ? ESP_OK : ESP_ERR_NO_MEM);
            } else {
                ESP_LOGE(TAG, "No se creó el bloqueo de presencia; la API no recibirá estados de nodo/gateway");
            }
            ESP_ERROR_CHECK(crear_tarea_gateway(procesar_telemetria_v3_central,
                "gateway_v3_http", 12288U, 3U, NULL) == pdPASS
                    ? ESP_OK : ESP_ERR_NO_MEM);
            if (!wifi_connected)
                ESP_LOGW(TAG, "API configurada; las tareas HTTP esperan la reconexión Wi-Fi para sincronizar y enviar");
        } else {
#if defined(CONFIG_TECLA_GATEWAY_TEST_FAST_CADENCE_30S) && CONFIG_TECLA_GATEWAY_TEST_FAST_CADENCE_30S && \
    (!defined(CONFIG_TECLA_GATEWAY_TEST_FAST_CADENCE_SEND_API) || \
     !CONFIG_TECLA_GATEWAY_TEST_FAST_CADENCE_SEND_API)
            ESP_ERROR_CHECK(crear_tarea_gateway(procesar_telemetria_v3_central,
                "gateway_v3_local", 4096U, 3U, NULL) == pdPASS
                    ? ESP_OK : ESP_ERR_NO_MEM);
#endif
            ESP_LOGI(TAG, "Sin ID, clave o URL API: sincronización y envío central desactivados");
        }
    }
#endif
    ESP_LOGI(TAG, "Gateway listo; envío central %s",
             network_settings.api_base_url[0] == '\0' ? "deshabilitado (sin URL de API)" : "configurado");
}
