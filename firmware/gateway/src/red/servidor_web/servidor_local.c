#include "servidor_local.h"
#include "pagina_local.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cJSON.h"
#include "esp_log.h"
#include "esp_http_server.h"
#include "esp_netif.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "lwip/inet.h"
#include "lwip/sockets.h"
#include "freertos/task.h"
#include "url_api_gateway.h"
#include "configuracion_red_gateway.h"
#include "battery_cadence.h"
#include "nvs.h"
#include "punto_acceso_gateway.h"

#define TECLA_MANAGEMENT_ACK_TIMEOUT_US UINT64_C(5000000)
#define TECLA_NETWORK_CONFIG_BODY_MAX 768U
#define TECLA_BATTERY_CONFIG_BODY_MAX 512U
#define TECLA_WIFI_SCAN_MAX_NETWORKS 32U
#define TECLA_WIFI_SCAN_SSID_LENGTH 33U
#define TECLA_LOCAL_MANAGEMENT_REASON_RAW_BUFFER_FULL UINT8_C(0x80)

static const char *TAG = "gateway_local";

static tecla_rssi_monitor_t *s_monitor;
static SemaphoreHandle_t s_monitor_mutex;
static tecla_gateway_reading_average_cache_t *s_average_cache;
static SemaphoreHandle_t s_average_mutex;
static tecla_gateway_reading_average_t s_average_snapshot[TECLA_GATEWAY_AVERAGE_MAX_SERIES];
static tecla_gateway_telemetry_cache_t *s_local_telemetry_cache;
static tecla_gateway_cached_maintenance_reading_t s_local_telemetry_snapshot[
    TECLA_GATEWAY_TELEMETRY_CACHE_CAPACITY];
static tecla_gateway_local_node_binding_t s_nodes[TECLA_LOCAL_SERVER_MAX_NODES];
static tecla_gateway_local_node_report_t s_node_reports[TECLA_LOCAL_SERVER_MAX_NODES];
static tecla_gateway_local_battery_report_t s_node_battery_reports[TECLA_LOCAL_SERVER_MAX_NODES];
static tecla_gateway_local_capability_t s_node_capabilities[TECLA_LOCAL_SERVER_MAX_NODES]
    [TECLA_LOCAL_SERVER_MAX_CAPABILITIES];
static tecla_gateway_local_manifest_node_t s_manifest_nodes[TECLA_LOCAL_SERVER_MAX_NODES];
static bool s_manifest_node_valid[TECLA_LOCAL_SERVER_MAX_NODES];
static uint8_t s_node_capability_counts[TECLA_LOCAL_SERVER_MAX_NODES];
static uint8_t s_node_capability_boot_ids[TECLA_LOCAL_SERVER_MAX_NODES][16];
static uint32_t s_node_capability_sequences[TECLA_LOCAL_SERVER_MAX_NODES];
static uint64_t s_node_capability_received_us[TECLA_LOCAL_SERVER_MAX_NODES];
static bool s_node_capability_valid[TECLA_LOCAL_SERVER_MAX_NODES];
static tecla_gateway_local_management_t s_node_management[TECLA_LOCAL_SERVER_MAX_NODES];
static tecla_gateway_local_registry_source_t s_registry_source =
    TECLA_LOCAL_REGISTRY_COMPILED_FALLBACK;
static uint8_t s_node_count;
static httpd_handle_t s_server;
static SemaphoreHandle_t s_network_mutex;

#define UNREGISTERED_MAX 16U
typedef struct {
    bool used;
    uint8_t mac[6];
    uint32_t reported_node_id;
    int8_t rssi_dbm;
    uint32_t attempts;
    uint64_t last_seen_us;
} unregistered_board_t;
static unregistered_board_t s_unregistered[UNREGISTERED_MAX];
static portMUX_TYPE s_unregistered_lock = portMUX_INITIALIZER_UNLOCKED;
static tecla_gateway_network_settings_t s_network_settings;
static tecla_battery_cadence_config_t s_battery_cadence_config;
static bool s_sta_connected;
typedef struct {
    char ssid[TECLA_WIFI_SCAN_SSID_LENGTH];
    int8_t rssi;
    uint8_t channel;
    bool secured;
} tecla_wifi_scan_result_t;
static tecla_wifi_scan_result_t s_wifi_scan_results[TECLA_WIFI_SCAN_MAX_NETWORKS];
static size_t s_wifi_scan_result_count;
static bool s_wifi_scan_running;
static bool s_wifi_scan_complete;
static esp_err_t s_wifi_scan_error;
static uint32_t s_radio_rx_dropped;
static uint32_t s_telemetry_pending;
static uint32_t s_telemetry_capacity;
static uint32_t s_telemetry_evicted;

static int local_node_index(uint32_t firmware_node_id);

esp_err_t tecla_gateway_local_server_get_battery_cadence_config(
    tecla_battery_cadence_config_t *config_out)
{
    if (config_out == NULL) return ESP_ERR_INVALID_ARG;
    if (s_network_mutex == NULL) {
        tecla_battery_cadence_get_default_config(config_out);
        return ESP_OK;
    }
    if (xSemaphoreTake(s_network_mutex, pdMS_TO_TICKS(100)) != pdTRUE)
        return ESP_ERR_TIMEOUT;
    *config_out = s_battery_cadence_config;
    xSemaphoreGive(s_network_mutex);
    return ESP_OK;
}

static esp_err_t page_handler(httpd_req_t *request)
{

    httpd_resp_set_type(request, "text/html; charset=utf-8");
    httpd_resp_set_hdr(request, "Cache-Control", "no-store");
    return httpd_resp_send(request, tecla_gateway_local_page_html(), HTTPD_RESP_USE_STRLEN);
}

static bool json_string_copy(cJSON *object, const char *name, char *out, size_t capacity,
                             bool required)
{
    cJSON *item = cJSON_GetObjectItemCaseSensitive(object, name);
    if (item == NULL) return !required;
    if (!cJSON_IsString(item) || item->valuestring == NULL) return false;
    const size_t length = strlen(item->valuestring);
    if (length >= capacity) return false;
    memcpy(out, item->valuestring, length + 1U);
    return true;
}

static bool request_from_gateway_softap(httpd_req_t *request)
{
    if (request == NULL) return false;
    const int socket_fd = httpd_req_to_sockfd(request);
    struct sockaddr_storage peer = {0};
    socklen_t peer_length = sizeof(peer);
    if (getpeername(socket_fd, (struct sockaddr *)&peer, &peer_length) != 0)
        return false;

    uint32_t client_ip = 0U;
    if (peer.ss_family == AF_INET) {
        const struct sockaddr_in *peer_ipv4 = (const struct sockaddr_in *)&peer;
        client_ip = ntohl(peer_ipv4->sin_addr.s_addr);
    } else if (peer.ss_family == AF_INET6) {
        const struct sockaddr_in6 *peer_ipv6 = (const struct sockaddr_in6 *)&peer;
        const uint8_t *address = peer_ipv6->sin6_addr.s6_addr;
        for (size_t i = 0U; i < 10U; ++i) {
            if (address[i] != 0U) return false;
        }
        if (address[10] != 0xffU || address[11] != 0xffU) return false;
        uint32_t ipv4_network_order = 0U;
        memcpy(&ipv4_network_order, &address[12], sizeof(ipv4_network_order));
        client_ip = ntohl(ipv4_network_order);
    } else {
        return false;
    }

    esp_netif_t *ap_netif = esp_netif_get_handle_from_ifkey("WIFI_AP_DEF");
    esp_netif_ip_info_t ap_info = {0};
    if (ap_netif == NULL || esp_netif_get_ip_info(ap_netif, &ap_info) != ESP_OK)
        return false;

    const uint32_t ap_ip = ntohl(ap_info.ip.addr);
    const uint32_t netmask = ntohl(ap_info.netmask.addr);
    return client_ip != ap_ip &&
        (client_ip & netmask) == (ap_ip & netmask);
}

static esp_err_t network_config_get_handler(httpd_req_t *request)
{
    if (s_network_mutex == NULL ||
        xSemaphoreTake(s_network_mutex, pdMS_TO_TICKS(100)) != pdTRUE) {
        httpd_resp_set_status(request, "503 Service Unavailable");
        return httpd_resp_sendstr(request, "configuration busy");
    }
    const tecla_gateway_network_settings_t settings = s_network_settings;
    const bool connected = s_sta_connected;
    xSemaphoreGive(s_network_mutex);

    uint8_t radio_channel = 0U;
    wifi_second_chan_t secondary_channel = WIFI_SECOND_CHAN_NONE;
    const bool radio_channel_valid =
        esp_wifi_get_channel(&radio_channel, &secondary_channel) == ESP_OK &&
        radio_channel >= 1U && radio_channel <= 14U;

    cJSON *root = cJSON_CreateObject();
    if (root == NULL) return ESP_ERR_NO_MEM;
    cJSON_AddStringToObject(root, "wifi_ssid", settings.wifi_ssid);
    cJSON_AddBoolToObject(root, "password_configured", settings.wifi_password[0] != '\0');
    cJSON_AddBoolToObject(root, "wifi_open",
        settings.wifi_ssid[0] != '\0' && settings.wifi_password[0] == '\0');
    cJSON_AddStringToObject(root, "api_base_url", settings.api_base_url);
    cJSON_AddBoolToObject(root, "sta_connected", connected);
    cJSON_AddBoolToObject(root, "api_configured", settings.api_base_url[0] != '\0');
    cJSON_AddBoolToObject(root, "radio_channel_valid", radio_channel_valid);
    if (radio_channel_valid)
        cJSON_AddNumberToObject(root, "radio_channel", radio_channel);
    uint8_t gateway_sta_mac[6] = {0U};
    if (esp_wifi_get_mac(WIFI_IF_STA, gateway_sta_mac) == ESP_OK) {
        char gateway_sta_mac_text[18];
        (void)snprintf(gateway_sta_mac_text, sizeof(gateway_sta_mac_text),
                       "%02X:%02X:%02X:%02X:%02X:%02X",
                       gateway_sta_mac[0], gateway_sta_mac[1], gateway_sta_mac[2],
                       gateway_sta_mac[3], gateway_sta_mac[4], gateway_sta_mac[5]);
        cJSON_AddStringToObject(root, "gateway_sta_mac", gateway_sta_mac_text);
    } else {
        cJSON_AddNullToObject(root, "gateway_sta_mac");
    }
    char *body = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    if (body == NULL) return ESP_ERR_NO_MEM;
    httpd_resp_set_type(request, "application/json; charset=utf-8");
    httpd_resp_set_hdr(request, "Cache-Control", "no-store");
    const esp_err_t err = httpd_resp_send(request, body, HTTPD_RESP_USE_STRLEN);
    cJSON_free(body);
    return err;
}

static bool scan_result_add_or_update(tecla_wifi_scan_result_t *results, size_t *count,
                                      const wifi_ap_record_t *record)
{
    if (results == NULL || count == NULL || record == NULL || record->ssid[0] == '\0' ||
        record->primary < 1U || record->primary > 13U) return true;

    char ssid[TECLA_WIFI_SCAN_SSID_LENGTH] = {0};
    memcpy(ssid, record->ssid, sizeof(ssid) - 1U);
    ssid[sizeof(ssid) - 1U] = '\0';
    for (size_t index = 0U; index < *count; ++index) {
        if (strcmp(results[index].ssid, ssid) == 0) {
            if (record->rssi > results[index].rssi) {
                results[index].rssi = record->rssi;
                results[index].channel = record->primary;
                results[index].secured = record->authmode != WIFI_AUTH_OPEN;
            }
            return true;
        }
    }
    if (*count >= TECLA_WIFI_SCAN_MAX_NETWORKS) return false;
    tecla_wifi_scan_result_t *result = &results[(*count)++];
    (void)snprintf(result->ssid, sizeof(result->ssid), "%s", ssid);
    result->rssi = record->rssi;
    result->channel = record->primary;
    result->secured = record->authmode != WIFI_AUTH_OPEN;
    return true;
}

static void wifi_scan_task(void *arg)
{
    (void)arg;
    tecla_wifi_scan_result_t results[TECLA_WIFI_SCAN_MAX_NETWORKS] = {0};
    size_t result_count = 0U;
    esp_err_t scan_error = ESP_OK;
    wifi_mode_t mode = WIFI_MODE_NULL;
    if (esp_wifi_get_mode(&mode) != ESP_OK ||
        (mode != WIFI_MODE_STA && mode != WIFI_MODE_APSTA)) {
        scan_error = ESP_ERR_INVALID_STATE;
    }

    uint8_t first_channel = 1U;
    uint8_t last_channel = 13U;
    wifi_country_t country = {0};
    if (scan_error == ESP_OK && esp_wifi_get_country(&country) == ESP_OK &&
        country.nchan > 0U) {
        first_channel = country.schan;
        const uint16_t country_last = (uint16_t)country.schan + country.nchan - 1U;
        if (country_last < last_channel) last_channel = (uint8_t)country_last;
    }
    for (uint8_t channel = first_channel; scan_error == ESP_OK &&
         channel <= last_channel; ++channel) {
        wifi_scan_config_t config = {
            .ssid = NULL,
            .bssid = NULL,
            .channel = channel,
            .show_hidden = false,
            .scan_type = WIFI_SCAN_TYPE_ACTIVE,
            .scan_time.active = {.min = 40U, .max = 120U},
        };
        scan_error = esp_wifi_scan_start(&config, true);
        if (scan_error != ESP_OK) break;

        uint16_t ap_count = 0U;
        scan_error = esp_wifi_scan_get_ap_num(&ap_count);
        if (scan_error != ESP_OK || ap_count == 0U) continue;
        if (ap_count > 64U) ap_count = 64U;
        wifi_ap_record_t *records = calloc(ap_count, sizeof(*records));
        if (records == NULL) {
            scan_error = ESP_ERR_NO_MEM;
            break;
        }
        scan_error = esp_wifi_scan_get_ap_records(&ap_count, records);
        if (scan_error == ESP_OK) {
            for (uint16_t index = 0U; index < ap_count; ++index) {
                if (!scan_result_add_or_update(results, &result_count, &records[index])) {
                    ESP_LOGW(TAG, "Se alcanzó el límite de redes Wi-Fi mostradas");
                    break;
                }
            }
        }
        free(records);
    }

    if (s_network_mutex != NULL &&
        xSemaphoreTake(s_network_mutex, portMAX_DELAY) == pdTRUE) {
        memcpy(s_wifi_scan_results, results, sizeof(results));
        s_wifi_scan_result_count = result_count;
        s_wifi_scan_error = scan_error;
        s_wifi_scan_complete = true;
        s_wifi_scan_running = false;
        xSemaphoreGive(s_network_mutex);
    }
    vTaskDelete(NULL);
}

static esp_err_t wifi_scan_get_handler(httpd_req_t *request)
{
    if (!request_from_gateway_softap(request)) {
        httpd_resp_send_err(request, HTTPD_403_FORBIDDEN,
                            "connect to the gateway access point to scan Wi-Fi");
        return ESP_ERR_INVALID_STATE;
    }
    if (s_network_mutex == NULL ||
        xSemaphoreTake(s_network_mutex, pdMS_TO_TICKS(100)) != pdTRUE) {
        httpd_resp_set_status(request, "503 Service Unavailable");
        return httpd_resp_sendstr(request, "configuration busy");
    }
    const bool running = s_wifi_scan_running;
    const bool complete = s_wifi_scan_complete;
    const esp_err_t scan_error = s_wifi_scan_error;
    const size_t count = s_wifi_scan_result_count;
    tecla_wifi_scan_result_t results[TECLA_WIFI_SCAN_MAX_NETWORKS] = {0};
    memcpy(results, s_wifi_scan_results, sizeof(results));
    xSemaphoreGive(s_network_mutex);

    cJSON *root = cJSON_CreateObject();
    cJSON *networks = cJSON_CreateArray();
    if (root == NULL || networks == NULL) {
        cJSON_Delete(root);
        cJSON_Delete(networks);
        return ESP_ERR_NO_MEM;
    }
    cJSON_AddBoolToObject(root, "scanning", running);
    cJSON_AddBoolToObject(root, "complete", complete);
    cJSON_AddStringToObject(root, "band", "2.4 GHz");
    if (complete && scan_error != ESP_OK)
        cJSON_AddStringToObject(root, "error", esp_err_to_name(scan_error));
    for (size_t index = 0U; index < count; ++index) {
        cJSON *item = cJSON_CreateObject();
        if (item == NULL) continue;
        cJSON_AddStringToObject(item, "ssid", results[index].ssid);
        cJSON_AddNumberToObject(item, "rssi", results[index].rssi);
        cJSON_AddNumberToObject(item, "channel", results[index].channel);
        cJSON_AddBoolToObject(item, "secured", results[index].secured);
        cJSON_AddItemToArray(networks, item);
    }
    cJSON_AddItemToObject(root, "networks", networks);
    char *body = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    if (body == NULL) return ESP_ERR_NO_MEM;
    httpd_resp_set_status(request, running ? "202 Accepted" : "200 OK");
    httpd_resp_set_type(request, "application/json; charset=utf-8");
    httpd_resp_set_hdr(request, "Cache-Control", "no-store");
    const esp_err_t err = httpd_resp_send(request, body, HTTPD_RESP_USE_STRLEN);
    cJSON_free(body);
    return err;
}

static esp_err_t wifi_scan_post_handler(httpd_req_t *request)
{
    if (!request_from_gateway_softap(request)) {
        httpd_resp_send_err(request, HTTPD_403_FORBIDDEN,
                            "connect to the gateway access point to scan Wi-Fi");
        return ESP_ERR_INVALID_STATE;
    }
    if (s_network_mutex == NULL ||
        xSemaphoreTake(s_network_mutex, pdMS_TO_TICKS(100)) != pdTRUE) {
        httpd_resp_set_status(request, "503 Service Unavailable");
        return httpd_resp_sendstr(request, "configuration busy");
    }
    if (s_wifi_scan_running) {
        xSemaphoreGive(s_network_mutex);
        httpd_resp_set_status(request, "202 Accepted");
        httpd_resp_set_type(request, "application/json; charset=utf-8");
        return httpd_resp_sendstr(request, "{\"scanning\":true}");
    }
    s_wifi_scan_running = true;
    s_wifi_scan_complete = false;
    s_wifi_scan_error = ESP_OK;
    s_wifi_scan_result_count = 0U;
    memset(s_wifi_scan_results, 0, sizeof(s_wifi_scan_results));
    xSemaphoreGive(s_network_mutex);

    if (xTaskCreate(wifi_scan_task, "gateway_wifi_scan", 4096U, NULL, 3U, NULL) != pdPASS) {
        if (xSemaphoreTake(s_network_mutex, pdMS_TO_TICKS(100)) == pdTRUE) {
            s_wifi_scan_running = false;
            s_wifi_scan_complete = true;
            s_wifi_scan_error = ESP_ERR_NO_MEM;
            xSemaphoreGive(s_network_mutex);
        }
        httpd_resp_set_status(request, "503 Service Unavailable");
        httpd_resp_sendstr(request, "could not start Wi-Fi scan");
        return ESP_ERR_NO_MEM;
    }
    httpd_resp_set_status(request, "202 Accepted");
    httpd_resp_set_type(request, "application/json; charset=utf-8");
    httpd_resp_set_hdr(request, "Cache-Control", "no-store");
    return httpd_resp_sendstr(request, "{\"scanning\":true}");
}

static bool json_uint32(cJSON *object, const char *name, uint32_t *value_out)
{
    cJSON *item = cJSON_GetObjectItemCaseSensitive(object, name);
    if (item == NULL || !cJSON_IsNumber(item) || value_out == NULL ||
        !isfinite(item->valuedouble) || item->valuedouble < 0.0 ||
        item->valuedouble > 86400.0 || floor(item->valuedouble) != item->valuedouble)
        return false;
    *value_out = (uint32_t)item->valuedouble;
    return true;
}

#define CADENCE_NVS_NAMESPACE "gw_cadence"
#define CADENCE_NVS_KEY "cfg_v1"
#define CADENCE_NVS_RECORD_V1_SIZE 24U
#define CADENCE_NVS_RECORD_SIZE 28U

// Registro v2: versión(1) umbrales alto/medio/bajo(3) intervalos alta/media/
// baja/crítica/corriente directa/sin batería (6 x uint32 LE) = 28 bytes.
// El v1 (24 bytes) tenía un solo intervalo "corriente directa o sin batería";
// al leerlo se usa ese valor para los dos campos nuevos.
static esp_err_t cadence_config_nvs_load(tecla_battery_cadence_config_t *config_out)
{
    nvs_handle_t handle;
    esp_err_t err = nvs_open(CADENCE_NVS_NAMESPACE, NVS_READONLY, &handle);
    if (err != ESP_OK) return err;
    uint8_t record[CADENCE_NVS_RECORD_SIZE] = {0};
    size_t length = sizeof(record);
    err = nvs_get_blob(handle, CADENCE_NVS_KEY, record, &length);
    nvs_close(handle);
    if (err != ESP_OK) return err;
    const bool v1 = length == CADENCE_NVS_RECORD_V1_SIZE && record[0] == 1U;
    const bool v2 = length == CADENCE_NVS_RECORD_SIZE && record[0] == 2U;
    if (!v1 && !v2) return ESP_ERR_INVALID_VERSION;
    const size_t value_count = v2 ? 6U : 5U;
    uint32_t values[6];
    for (size_t i = 0U; i < value_count; ++i) {
        const uint8_t *v = record + 4U + (i * 4U);
        values[i] = (uint32_t)v[0] | ((uint32_t)v[1] << 8) |
            ((uint32_t)v[2] << 16) | ((uint32_t)v[3] << 24);
    }
    const tecla_battery_cadence_config_t loaded = {
        .high_threshold_percent = record[1],
        .mid_threshold_percent = record[2],
        .low_threshold_percent = record[3],
        .high_interval_seconds = values[0],
        .mid_interval_seconds = values[1],
        .low_interval_seconds = values[2],
        .critical_interval_seconds = values[3],
        .fixed_power_interval_seconds = values[4],
        .no_battery_interval_seconds = v2 ? values[5] : values[4],
    };
    if (!tecla_battery_cadence_config_valid(&loaded)) return ESP_ERR_INVALID_STATE;
    *config_out = loaded;
    return ESP_OK;
}

static esp_err_t cadence_config_nvs_save(const tecla_battery_cadence_config_t *config)
{
    uint8_t record[CADENCE_NVS_RECORD_SIZE] = {0};
    record[0] = 2U;
    record[1] = config->high_threshold_percent;
    record[2] = config->mid_threshold_percent;
    record[3] = config->low_threshold_percent;
    const uint32_t values[6] = {
        config->high_interval_seconds, config->mid_interval_seconds,
        config->low_interval_seconds, config->critical_interval_seconds,
        config->fixed_power_interval_seconds, config->no_battery_interval_seconds,
    };
    for (size_t i = 0U; i < 6U; ++i) {
        uint8_t *v = record + 4U + (i * 4U);
        v[0] = (uint8_t)values[i];
        v[1] = (uint8_t)(values[i] >> 8);
        v[2] = (uint8_t)(values[i] >> 16);
        v[3] = (uint8_t)(values[i] >> 24);
    }
    nvs_handle_t handle;
    esp_err_t err = nvs_open(CADENCE_NVS_NAMESPACE, NVS_READWRITE, &handle);
    if (err != ESP_OK) return err;
    err = nvs_set_blob(handle, CADENCE_NVS_KEY, record, sizeof(record));
    if (err == ESP_OK) err = nvs_commit(handle);
    nvs_close(handle);
    return err;
}

static esp_err_t battery_config_get_handler(httpd_req_t *request)
{
    tecla_battery_cadence_config_t config = {0};
    if (tecla_gateway_local_server_get_battery_cadence_config(&config) != ESP_OK) {
        httpd_resp_set_status(request, "503 Service Unavailable");
        return httpd_resp_sendstr(request, "configuration busy");
    }
    cJSON *root = cJSON_CreateObject();
    if (root == NULL) return ESP_ERR_NO_MEM;
    cJSON_AddNumberToObject(root, "low_threshold_percent", config.low_threshold_percent);
    cJSON_AddNumberToObject(root, "mid_threshold_percent", config.mid_threshold_percent);
    cJSON_AddNumberToObject(root, "high_threshold_percent", config.high_threshold_percent);
    cJSON_AddNumberToObject(root, "critical_interval_seconds",
                            config.critical_interval_seconds);
    cJSON_AddNumberToObject(root, "low_interval_seconds", config.low_interval_seconds);
    cJSON_AddNumberToObject(root, "mid_interval_seconds", config.mid_interval_seconds);
    cJSON_AddNumberToObject(root, "high_interval_seconds", config.high_interval_seconds);
    cJSON_AddNumberToObject(root, "fixed_power_interval_seconds",
                            config.fixed_power_interval_seconds);
    cJSON_AddNumberToObject(root, "no_battery_interval_seconds",
                            config.no_battery_interval_seconds);
    cJSON_AddStringToObject(root, "persistence", "nvs");
    char *body = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    if (body == NULL) return ESP_ERR_NO_MEM;
    httpd_resp_set_type(request, "application/json; charset=utf-8");
    httpd_resp_set_hdr(request, "Cache-Control", "no-store");
    const esp_err_t err = httpd_resp_send(request, body, HTTPD_RESP_USE_STRLEN);
    cJSON_free(body);
    return err;
}

static esp_err_t battery_config_post_handler(httpd_req_t *request)
{
    if (!request_from_gateway_softap(request)) {
        httpd_resp_send_err(request, HTTPD_403_FORBIDDEN,
                            "connect to the gateway access point to change settings");
        return ESP_ERR_INVALID_STATE;
    }
    if (request->content_len <= 0 ||
        (size_t)request->content_len > TECLA_BATTERY_CONFIG_BODY_MAX) {
        httpd_resp_send_err(request, HTTPD_400_BAD_REQUEST, "invalid request size");
        return ESP_ERR_INVALID_SIZE;
    }
    const size_t body_size = (size_t)request->content_len;
    char *body = calloc(body_size + 1U, 1U);
    if (body == NULL) return ESP_ERR_NO_MEM;
    size_t received = 0U;
    while (received < body_size) {
        const int count = httpd_req_recv(request, body + received, body_size - received);
        if (count <= 0) {
            free(body);
            httpd_resp_send_err(request, HTTPD_400_BAD_REQUEST, "incomplete request body");
            return ESP_FAIL;
        }
        received += (size_t)count;
    }
    cJSON *root = cJSON_Parse(body);
    free(body);
    if (!cJSON_IsObject(root)) {
        cJSON_Delete(root);
        httpd_resp_send_err(request, HTTPD_400_BAD_REQUEST, "invalid JSON");
        return ESP_ERR_INVALID_ARG;
    }
    uint32_t low_threshold = 0U, mid_threshold = 0U, high_threshold = 0U;
    tecla_battery_cadence_config_t candidate = {0};
    const bool fields_valid =
        json_uint32(root, "low_threshold_percent", &low_threshold) &&
        json_uint32(root, "mid_threshold_percent", &mid_threshold) &&
        json_uint32(root, "high_threshold_percent", &high_threshold) &&
        json_uint32(root, "critical_interval_seconds", &candidate.critical_interval_seconds) &&
        json_uint32(root, "low_interval_seconds", &candidate.low_interval_seconds) &&
        json_uint32(root, "mid_interval_seconds", &candidate.mid_interval_seconds) &&
        json_uint32(root, "high_interval_seconds", &candidate.high_interval_seconds) &&
        json_uint32(root, "fixed_power_interval_seconds",
                    &candidate.fixed_power_interval_seconds) &&
        json_uint32(root, "no_battery_interval_seconds",
                    &candidate.no_battery_interval_seconds);
    cJSON_Delete(root);
    if (!fields_valid || low_threshold > UINT8_MAX || mid_threshold > UINT8_MAX ||
        high_threshold > UINT8_MAX) {
        httpd_resp_send_err(request, HTTPD_400_BAD_REQUEST, "missing or invalid fields");
        return ESP_ERR_INVALID_ARG;
    }
    candidate.low_threshold_percent = (uint8_t)low_threshold;
    candidate.mid_threshold_percent = (uint8_t)mid_threshold;
    candidate.high_threshold_percent = (uint8_t)high_threshold;
    if (!tecla_battery_cadence_config_valid(&candidate)) {
        httpd_resp_send_err(request, HTTPD_400_BAD_REQUEST,
            "thresholds must increase; intervals must be 30-65535 seconds and increase as battery falls");
        return ESP_ERR_INVALID_ARG;
    }
    if (s_network_mutex == NULL ||
        xSemaphoreTake(s_network_mutex, pdMS_TO_TICKS(100)) != pdTRUE) {
        httpd_resp_set_status(request, "503 Service Unavailable");
        httpd_resp_sendstr(request, "configuration busy");
        return ESP_ERR_TIMEOUT;
    }
    const esp_err_t save_err = cadence_config_nvs_save(&candidate);
    if (save_err != ESP_OK) {
        xSemaphoreGive(s_network_mutex);
        ESP_LOGE(TAG, "No se pudo guardar la cadencia en NVS (%s)", esp_err_to_name(save_err));
        httpd_resp_send_err(request, HTTPD_500_INTERNAL_SERVER_ERROR, "could not save");
        return save_err;
    }
    s_battery_cadence_config = candidate;
    xSemaphoreGive(s_network_mutex);
    ESP_LOGI(TAG, "Cadencia local guardada: alta %lu s, media %lu s, baja %lu s, crítica %lu s, corriente directa %lu s, sin batería válida %lu s",
        (unsigned long)candidate.high_interval_seconds,
        (unsigned long)candidate.mid_interval_seconds,
        (unsigned long)candidate.low_interval_seconds,
        (unsigned long)candidate.critical_interval_seconds,
        (unsigned long)candidate.fixed_power_interval_seconds,
        (unsigned long)candidate.no_battery_interval_seconds);
    httpd_resp_set_type(request, "application/json; charset=utf-8");
    httpd_resp_set_hdr(request, "Cache-Control", "no-store");
    return httpd_resp_sendstr(request,
        "{\"saved\":true,\"persistence\":\"nvs\",\"restart_required\":false}");
}

static void restart_gateway_task(void *arg)
{
    (void)arg;
    vTaskDelay(pdMS_TO_TICKS(1200U));
    esp_restart();
    vTaskDelete(NULL);
}

static char s_ap_ssid[TECLA_GATEWAY_AP_SSID_CAPACITY];
static bool s_ap_custom;

void tecla_gateway_local_server_set_ap_info(const char *ssid, bool custom)
{
    if (ssid != NULL) (void)snprintf(s_ap_ssid, sizeof(s_ap_ssid), "%s", ssid);
    s_ap_custom = custom;
}

void tecla_gateway_local_server_record_unregistered(const uint8_t mac[6],
    uint32_t reported_node_id, int8_t rssi_dbm, uint64_t now_us)
{
    if (mac == NULL) return;
    taskENTER_CRITICAL(&s_unregistered_lock);
    size_t slot = UNREGISTERED_MAX;
    size_t oldest = 0U;
    for (size_t i = 0U; i < UNREGISTERED_MAX; ++i) {
        if (s_unregistered[i].used && memcmp(s_unregistered[i].mac, mac, 6U) == 0) {
            slot = i;
            break;
        }
        if (!s_unregistered[i].used) {
            if (slot == UNREGISTERED_MAX) slot = i;
        } else if (s_unregistered[oldest].used &&
                   s_unregistered[i].last_seen_us < s_unregistered[oldest].last_seen_us) {
            oldest = i;
        }
    }
    if (slot == UNREGISTERED_MAX) slot = oldest;  // Lleno: reemplaza la más vieja.
    unregistered_board_t *board = &s_unregistered[slot];
    if (!board->used || memcmp(board->mac, mac, 6U) != 0) {
        memset(board, 0, sizeof(*board));
        memcpy(board->mac, mac, 6U);
        board->used = true;
    }
    board->reported_node_id = reported_node_id;
    board->rssi_dbm = rssi_dbm;
    board->last_seen_us = now_us;
    if (board->attempts < UINT32_MAX) board->attempts++;
    taskEXIT_CRITICAL(&s_unregistered_lock);
}

static esp_err_t unregistered_get_handler(httpd_req_t *request)
{
    unregistered_board_t copy[UNREGISTERED_MAX];
    taskENTER_CRITICAL(&s_unregistered_lock);
    memcpy(copy, s_unregistered, sizeof(copy));
    taskEXIT_CRITICAL(&s_unregistered_lock);
    const uint64_t now_us = (uint64_t)esp_timer_get_time();
    cJSON *root = cJSON_CreateObject();
    cJSON *boards = cJSON_CreateArray();
    if (root == NULL || boards == NULL) {
        cJSON_Delete(root);
        cJSON_Delete(boards);
        return ESP_ERR_NO_MEM;
    }
    cJSON_AddItemToObject(root, "boards", boards);
    for (size_t i = 0U; i < UNREGISTERED_MAX; ++i) {
        if (!copy[i].used) continue;
        cJSON *board = cJSON_CreateObject();
        if (board == NULL) break;
        char mac_text[18];
        snprintf(mac_text, sizeof(mac_text), "%02X:%02X:%02X:%02X:%02X:%02X",
                 copy[i].mac[0], copy[i].mac[1], copy[i].mac[2],
                 copy[i].mac[3], copy[i].mac[4], copy[i].mac[5]);
        cJSON_AddStringToObject(board, "mac", mac_text);
        cJSON_AddNumberToObject(board, "reported_node_id", copy[i].reported_node_id);
        cJSON_AddNumberToObject(board, "rssi_dbm", copy[i].rssi_dbm);
        cJSON_AddNumberToObject(board, "attempts", copy[i].attempts);
        cJSON_AddNumberToObject(board, "age_seconds",
            now_us >= copy[i].last_seen_us
                ? (double)((now_us - copy[i].last_seen_us) / 1000000ULL) : 0.0);
        cJSON_AddItemToArray(boards, board);
    }
    char *body = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    if (body == NULL) return ESP_ERR_NO_MEM;
    httpd_resp_set_type(request, "application/json; charset=utf-8");
    httpd_resp_set_hdr(request, "Cache-Control", "no-store");
    const esp_err_t err = httpd_resp_send(request, body, HTTPD_RESP_USE_STRLEN);
    cJSON_free(body);
    return err;
}

static esp_err_t ap_config_get_handler(httpd_req_t *request)
{
    cJSON *root = cJSON_CreateObject();
    if (root == NULL) return ESP_ERR_NO_MEM;
    cJSON_AddStringToObject(root, "ssid", s_ap_ssid);
    cJSON_AddBoolToObject(root, "custom", s_ap_custom);
    cJSON_AddStringToObject(root, "reset_hint",
        "Con el gateway encendido, mantenga presionado BOOT 5 s");
    char *body = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    if (body == NULL) return ESP_ERR_NO_MEM;
    httpd_resp_set_type(request, "application/json; charset=utf-8");
    httpd_resp_set_hdr(request, "Cache-Control", "no-store");
    const esp_err_t err = httpd_resp_send(request, body, HTTPD_RESP_USE_STRLEN);
    cJSON_free(body);
    return err;
}

static esp_err_t ap_config_post_handler(httpd_req_t *request)
{
    if (!request_from_gateway_softap(request)) {
        httpd_resp_send_err(request, HTTPD_403_FORBIDDEN,
                            "connect to the gateway access point to change settings");
        return ESP_ERR_INVALID_STATE;
    }
    if (request->content_len <= 0 || request->content_len > 256) {
        httpd_resp_send_err(request, HTTPD_400_BAD_REQUEST, "invalid request size");
        return ESP_ERR_INVALID_SIZE;
    }
    char body[257] = {0};
    size_t received = 0U;
    while (received < (size_t)request->content_len) {
        const int count = httpd_req_recv(request, body + received,
            (size_t)request->content_len - received);
        if (count <= 0) {
            httpd_resp_send_err(request, HTTPD_400_BAD_REQUEST, "incomplete request body");
            return ESP_FAIL;
        }
        received += (size_t)count;
    }
    cJSON *root = cJSON_Parse(body);
    const cJSON *ssid = cJSON_GetObjectItemCaseSensitive(root, "ssid");
    const cJSON *password = cJSON_GetObjectItemCaseSensitive(root, "password");
    tecla_gateway_ap_settings_t candidate = {0};
    bool fields_ok = cJSON_IsString(ssid) && cJSON_IsString(password) &&
        ssid->valuestring != NULL && password->valuestring != NULL &&
        strlen(ssid->valuestring) < sizeof(candidate.ssid) &&
        strlen(password->valuestring) < sizeof(candidate.password);
    if (fields_ok) {
        memcpy(candidate.ssid, ssid->valuestring, strlen(ssid->valuestring));
        memcpy(candidate.password, password->valuestring, strlen(password->valuestring));
    }
    cJSON_Delete(root);
    if (!fields_ok || !tecla_gateway_ap_settings_valid(&candidate)) {
        httpd_resp_send_err(request, HTTPD_400_BAD_REQUEST,
            "SSID 1-32 characters; WPA2 password 8-63 printable characters");
        return ESP_ERR_INVALID_ARG;
    }
    const esp_err_t err = tecla_gateway_ap_settings_save(&candidate);
    if (err != ESP_OK) {
        httpd_resp_send_err(request, HTTPD_500_INTERNAL_SERVER_ERROR, "could not save");
        return err;
    }
    ESP_LOGW(TAG, "Punto de acceso guardado: SSID \"%s\"; reiniciando", candidate.ssid);
    httpd_resp_set_type(request, "application/json; charset=utf-8");
    httpd_resp_set_hdr(request, "Cache-Control", "no-store");
    const esp_err_t send_err = httpd_resp_sendstr(request,
        "{\"saved\":true,\"restart_required\":true}");
    if (xTaskCreate(restart_gateway_task, "gateway_ap_restart", 2048U,
            NULL, 3U, NULL) != pdPASS)
        esp_restart();
    return send_err;
}

static esp_err_t network_config_post_handler(httpd_req_t *request)
{
    if (!request_from_gateway_softap(request)) {
        httpd_resp_send_err(request, HTTPD_403_FORBIDDEN,
                            "connect to the gateway access point to change settings");
        return ESP_ERR_INVALID_STATE;
    }
    if (request->content_len <= 0 ||
        (size_t)request->content_len > TECLA_NETWORK_CONFIG_BODY_MAX) {
        httpd_resp_send_err(request, HTTPD_400_BAD_REQUEST, "invalid request size");
        return ESP_ERR_INVALID_SIZE;
    }
    const size_t body_size = (size_t)request->content_len;
    char *body = calloc(body_size + 1U, 1U);
    if (body == NULL) return ESP_ERR_NO_MEM;
    size_t received = 0U;
    while (received < body_size) {
        const int count = httpd_req_recv(request, body + received, body_size - received);
        if (count <= 0) {
            free(body);
            httpd_resp_send_err(request, HTTPD_400_BAD_REQUEST, "incomplete request body");
            return ESP_FAIL;
        }
        received += (size_t)count;
    }

    cJSON *root = cJSON_Parse(body);
    free(body);
    if (!cJSON_IsObject(root)) {
        cJSON_Delete(root);
        httpd_resp_send_err(request, HTTPD_400_BAD_REQUEST, "invalid JSON");
        return ESP_ERR_INVALID_ARG;
    }

    char new_ssid[TECLA_GATEWAY_WIFI_SSID_CAPACITY] = {0};
    char new_password[TECLA_GATEWAY_WIFI_PASSWORD_CAPACITY] = {0};
    char new_api_url[TECLA_GATEWAY_API_BASE_URL_CAPACITY] = {0};
    cJSON *open_network_item = cJSON_GetObjectItemCaseSensitive(root, "wifi_open");
    if (open_network_item != NULL && !cJSON_IsBool(open_network_item)) {
        cJSON_Delete(root);
        httpd_resp_send_err(request, HTTPD_400_BAD_REQUEST,
                            "wifi_open must be a boolean");
        return ESP_ERR_INVALID_ARG;
    }
    const bool new_wifi_open = cJSON_IsTrue(open_network_item);
    const bool fields_valid =
        json_string_copy(root, "wifi_ssid", new_ssid, sizeof(new_ssid), true) &&
        json_string_copy(root, "wifi_password", new_password, sizeof(new_password), true) &&
        json_string_copy(root, "api_base_url", new_api_url, sizeof(new_api_url), true);
    cJSON_Delete(root);
    if (!fields_valid) {
        httpd_resp_send_err(request, HTTPD_400_BAD_REQUEST, "missing or oversized fields");
        return ESP_ERR_INVALID_ARG;
    }
    char api_test_url[TECLA_GATEWAY_API_BASE_URL_CAPACITY];
    if (new_api_url[0] != '\0' &&
        tecla_gateway_api_url_build(new_api_url, "/lecturas", api_test_url,
                                    sizeof(api_test_url)) != TECLA_GATEWAY_URL_OK) {
        httpd_resp_send_err(request, HTTPD_400_BAD_REQUEST, "invalid API base URL");
        return ESP_ERR_INVALID_ARG;
    }

    if (s_network_mutex == NULL ||
        xSemaphoreTake(s_network_mutex, pdMS_TO_TICKS(100)) != pdTRUE) {
        httpd_resp_set_status(request, "503 Service Unavailable");
        httpd_resp_sendstr(request, "configuration busy");
        return ESP_ERR_TIMEOUT;
    }
    tecla_gateway_network_settings_t candidate = s_network_settings;
    (void)snprintf(candidate.wifi_ssid, sizeof(candidate.wifi_ssid), "%s", new_ssid);
    (void)snprintf(candidate.api_base_url, sizeof(candidate.api_base_url), "%s", new_api_url);
    if (new_wifi_open && (new_ssid[0] == '\0' || new_password[0] != '\0')) {
        xSemaphoreGive(s_network_mutex);
        httpd_resp_send_err(request, HTTPD_400_BAD_REQUEST,
                            "an open network requires an SSID and no password");
        return ESP_ERR_INVALID_ARG;
    } else if (new_ssid[0] == '\0') {
        candidate.wifi_password[0] = '\0';
    } else if (new_wifi_open) {
        candidate.wifi_password[0] = '\0';
    } else if (new_password[0] != '\0') {
        (void)snprintf(candidate.wifi_password, sizeof(candidate.wifi_password), "%s",
                       new_password);
    } else if (strcmp(new_ssid, s_network_settings.wifi_ssid) != 0 ||
               s_network_settings.wifi_password[0] == '\0') {
        xSemaphoreGive(s_network_mutex);
        httpd_resp_send_err(request, HTTPD_400_BAD_REQUEST,
                            "enter an 8-63 character password or select an open network");
        return ESP_ERR_INVALID_ARG;
    }
    if (!tecla_gateway_network_settings_valid(&candidate)) {
        xSemaphoreGive(s_network_mutex);
        httpd_resp_send_err(request, HTTPD_400_BAD_REQUEST, "invalid network settings");
        return ESP_ERR_INVALID_ARG;
    }
    const esp_err_t save_err = tecla_gateway_network_settings_save(&candidate);
    if (save_err == ESP_OK) s_network_settings = candidate;
    xSemaphoreGive(s_network_mutex);
    if (save_err != ESP_OK) {
        ESP_LOGE(TAG, "No se pudo persistir configuración de red (%s)", esp_err_to_name(save_err));
        httpd_resp_send_err(request, HTTPD_500_INTERNAL_SERVER_ERROR, "could not save settings");
        return save_err;
    }

    httpd_resp_set_status(request, "202 Accepted");
    httpd_resp_set_type(request, "application/json; charset=utf-8");
    const esp_err_t response_err = httpd_resp_sendstr(request,
        "{\"saved\":true,\"restart_required\":true}");
    if (xTaskCreate(restart_gateway_task, "gateway_net_restart", 2048U,
                    NULL, 5U, NULL) != pdPASS) {
        ESP_LOGE(TAG, "Configuración persistida; reinicie el gateway manualmente para aplicarla");
    }
    return response_err;
}

void tecla_gateway_local_server_set_network_status(bool sta_connected)
{
    if (s_network_mutex == NULL ||
        xSemaphoreTake(s_network_mutex, pdMS_TO_TICKS(100)) != pdTRUE) return;
    s_sta_connected = sta_connected;
    xSemaphoreGive(s_network_mutex);
}

void tecla_gateway_local_server_set_queue_metrics(uint32_t radio_rx_dropped,
    uint8_t telemetry_pending, uint8_t telemetry_capacity,
    uint32_t telemetry_evicted)
{
    __atomic_store_n(&s_radio_rx_dropped, radio_rx_dropped, __ATOMIC_RELAXED);
    __atomic_store_n(&s_telemetry_pending, telemetry_pending, __ATOMIC_RELAXED);
    __atomic_store_n(&s_telemetry_capacity, telemetry_capacity, __ATOMIC_RELAXED);
    __atomic_store_n(&s_telemetry_evicted, telemetry_evicted, __ATOMIC_RELAXED);
}

static const char *registry_source_name(tecla_gateway_local_registry_source_t source)
{
    switch (source) {
    case TECLA_LOCAL_REGISTRY_API_CURRENT: return "manifiesto de API recién consultado";
    case TECLA_LOCAL_REGISTRY_LAST_KNOWN_GOOD:
        return "última lista válida de nodos y MAC guardada";
    case TECLA_LOCAL_REGISTRY_INVALID_SNAPSHOT: return "registro local inválido; revisión necesaria";
    case TECLA_LOCAL_REGISTRY_TEST_FIXTURE: return "asignaciones temporales de prueba";
    case TECLA_LOCAL_REGISTRY_COMPILED_FALLBACK:
    default: return "configuración compilada de respaldo";
    }
}

static bool local_state_is_operational(const char *state)
{
    return state != NULL &&
        (strcmp(state, "OPERATIVO") == 0 || strcmp(state, "ACTIVO") == 0);
}

static uint32_t valid_cadence_or_default(uint32_t seconds)
{
#if defined(CONFIG_TECLA_GATEWAY_TEST_FAST_CADENCE_30S) && CONFIG_TECLA_GATEWAY_TEST_FAST_CADENCE_30S
    (void)seconds;
    return 30U;
#else
    return seconds >= 60U && seconds <= 86400U ? seconds : 0U;
#endif
}

// Copia de la cadencia local tomada antes del mutex de monitoreo (solo la usa
// el servidor HTTP, que atiende una petición a la vez).
static tecla_battery_cadence_config_t s_page_cadence_config;

// Cadencia que el gateway indica al nodo, según su configuración local.
// Debe llamarse con s_monitor_mutex tomado.
static uint32_t local_cadence_seconds_locked(uint8_t node_index,
    const tecla_battery_cadence_config_t *config)
{
    if (node_index >= TECLA_LOCAL_SERVER_MAX_NODES) return 0U;
    const bool fixed_power = s_manifest_node_valid[node_index] &&
        s_manifest_nodes[node_index].fixed_power;
    const tecla_gateway_local_battery_report_t *battery =
        &s_node_battery_reports[node_index];
    const bool battery_valid = battery->valid && battery->battery_percent <= 100U;
    uint32_t seconds = 0U;
    if (!tecla_battery_cadence_local_interval(config, fixed_power, battery_valid,
            battery_valid ? (float)battery->battery_percent : 0.0f, &seconds))
        return 0U;
    return seconds;
}

static uint32_t expected_node_report_interval_seconds(uint8_t node_index,
                                                       bool *uses_management)
{
    const tecla_gateway_local_node_report_t *report =
        node_index < TECLA_LOCAL_SERVER_MAX_NODES ? &s_node_reports[node_index] : NULL;
    const tecla_gateway_local_manifest_node_t *manifest =
        node_index < TECLA_LOCAL_SERVER_MAX_NODES && s_manifest_node_valid[node_index]
            ? &s_manifest_nodes[node_index] : NULL;
    bool operational = false;
    if (report != NULL && report->valid && report->effective_mode == 1U) {
        operational = true;
    } else if ((report == NULL || !report->valid ||
                (report->effective_mode != 2U && report->effective_mode != 3U)) &&
               manifest != NULL) {
        operational = local_state_is_operational(manifest->administrative_state);
    }
    if (uses_management != NULL) *uses_management = !operational;
#if !(defined(CONFIG_TECLA_GATEWAY_TEST_FAST_CADENCE_30S) && CONFIG_TECLA_GATEWAY_TEST_FAST_CADENCE_30S)
    // El gateway decide la cadencia con su configuración local.
    if (report != NULL || manifest != NULL) {
        const uint32_t local_seconds =
            local_cadence_seconds_locked(node_index, &s_page_cadence_config);
        if (local_seconds != 0U) return local_seconds;
    }
#endif

    if (operational) {
        if (report != NULL && report->valid && report->sample_interval_s >= 60U)
            return valid_cadence_or_default(report->sample_interval_s);
        if (manifest != NULL)
            return valid_cadence_or_default(manifest->sample_interval_seconds);
    } else if (manifest != NULL) {
        return valid_cadence_or_default(manifest->management_poll_interval_seconds);
    } else if (report != NULL && report->valid && report->sample_interval_s >= 60U) {
        return valid_cadence_or_default(report->sample_interval_s);
    }
#if defined(CONFIG_TECLA_GATEWAY_TEST_FAST_CADENCE_30S) && CONFIG_TECLA_GATEWAY_TEST_FAST_CADENCE_30S
    if (uses_management != NULL) *uses_management = false;
    return 30U;
#else
    return 0U;
#endif
}

static void add_rssi_to_json(cJSON *node_json, uint8_t node_index,
                             uint64_t now_us)
{
    if (node_index >= TECLA_LOCAL_SERVER_MAX_NODES) return;
    const uint32_t firmware_node_id = s_nodes[node_index].firmware_node_id;
    bool uses_management = true;
    const uint32_t expected_seconds =
        expected_node_report_interval_seconds(node_index, &uses_management);
    const uint64_t stale_after_us = expected_seconds == 0U
        ? 0U : tecla_rssi_stale_after_us(expected_seconds);
    tecla_rssi_snapshot_t snapshot = {0};
    const bool found = tecla_rssi_monitor_snapshot(s_monitor, firmware_node_id,
        now_us, stale_after_us, &snapshot);
    cJSON *rssi = cJSON_CreateObject();
    if (rssi == NULL) return;
    cJSON_AddBoolToObject(rssi, "has_sample", found);
    cJSON_AddBoolToObject(rssi, "expected_interval_known", expected_seconds != 0U);
    if (expected_seconds != 0U)
        cJSON_AddNumberToObject(rssi, "expected_interval_seconds", expected_seconds);
    else
        cJSON_AddNullToObject(rssi, "expected_interval_seconds");
    cJSON_AddNumberToObject(rssi, "stale_after_seconds",
        (double)(stale_after_us / UINT64_C(1000000)));
    cJSON_AddStringToObject(rssi, "expected_interval_kind",
        uses_management ? "GESTION" : "LECTURA");
    if (expected_seconds != 0U)
        cJSON_AddNumberToObject(rssi, "next_expected_in_seconds",
            found ? tecla_rssi_next_expected_in_seconds(snapshot.age_us, expected_seconds)
                  : expected_seconds);
    else
        cJSON_AddNullToObject(rssi, "next_expected_in_seconds");
    if (found) {
        cJSON_AddNumberToObject(rssi, "last_dbm", snapshot.last_dbm);
        cJSON_AddNumberToObject(rssi, "age_ms", (double)(snapshot.age_us / 1000U));
        cJSON_AddBoolToObject(rssi, "stale", snapshot.stale);
        cJSON_AddNumberToObject(rssi, "count", snapshot.sample_count);
        cJSON_AddNumberToObject(rssi, "min_dbm", snapshot.min_dbm);
        cJSON_AddNumberToObject(rssi, "average_dbm", snapshot.average_dbm);
        cJSON_AddNumberToObject(rssi, "max_dbm", snapshot.max_dbm);
    } else {
        cJSON_AddNullToObject(rssi, "last_dbm");
        cJSON_AddNullToObject(rssi, "age_ms");
        cJSON_AddBoolToObject(rssi, "stale", false);
        cJSON_AddNumberToObject(rssi, "count", 0U);
        cJSON_AddNullToObject(rssi, "min_dbm");
        cJSON_AddNullToObject(rssi, "average_dbm");
        cJSON_AddNullToObject(rssi, "max_dbm");
    }
    cJSON_AddItemToObject(node_json, "rssi", rssi);
}

static void add_report_to_json(cJSON *node_json,
                               const tecla_gateway_local_node_report_t *report,
                               uint64_t now_us)
{
    if (report == NULL || !report->valid) {
        cJSON_AddNullToObject(node_json, "last_report");
        return;
    }
    cJSON *last = cJSON_CreateObject();
    cJSON *readings = cJSON_CreateArray();
    if (last == NULL || readings == NULL) {
        cJSON_Delete(last);
        cJSON_Delete(readings);
        return;
    }
    const uint64_t age_us = now_us >= report->received_monotonic_us
        ? now_us - report->received_monotonic_us : 0U;
    cJSON_AddNumberToObject(last, "protocol_version", report->protocol_version);
    cJSON_AddNumberToObject(last, "sequence", report->sequence);
    cJSON_AddNumberToObject(last, "age_ms", (double)(age_us / 1000U));
    if (report->effective_mode == 0U)
        cJSON_AddNullToObject(last, "effective_mode");
    else
        cJSON_AddNumberToObject(last, "effective_mode", report->effective_mode);
    if (report->node_health == 0U)
        cJSON_AddNullToObject(last, "node_health");
    else
        cJSON_AddNumberToObject(last, "node_health", report->node_health);
    if (report->battery_percent > 100U)
        cJSON_AddNullToObject(last, "battery_percent");
    else
        cJSON_AddNumberToObject(last, "battery_percent", report->battery_percent);
    if (report->sample_interval_s == 0U)
        cJSON_AddNullToObject(last, "sample_interval_s");
    else
        cJSON_AddNumberToObject(last, "sample_interval_s", report->sample_interval_s);
    for (uint8_t i = 0U; i < report->reading_count; ++i) {
        const tecla_gateway_local_reading_t *reading = &report->readings[i];
        cJSON *item = cJSON_CreateObject();
        if (item == NULL) continue;
        cJSON_AddNumberToObject(item, "slot_code", reading->slot_code);
        cJSON_AddNumberToObject(item, "measurement_code", reading->measurement_code);
        cJSON_AddNumberToObject(item, "sensor_health", reading->sensor_health);
        cJSON_AddNumberToObject(item, "value", reading->value);
        cJSON_AddItemToArray(readings, item);
    }
    cJSON_AddItemToObject(last, "readings", readings);
    cJSON_AddItemToObject(node_json, "last_report", last);
}

static void add_battery_report_to_json(cJSON *node_json,
    const tecla_gateway_local_battery_report_t *report, uint64_t now_us)
{
    if (report == NULL || !report->valid) {
        cJSON_AddNullToObject(node_json, "battery_report");
        return;
    }
    cJSON *battery = cJSON_CreateObject();
    if (battery == NULL) return;
    const uint64_t age_us = now_us >= report->received_monotonic_us
        ? now_us - report->received_monotonic_us : 0U;
    if (report->battery_millivolts == UINT16_MAX)
        cJSON_AddNullToObject(battery, "battery_millivolts");
    else
        cJSON_AddNumberToObject(battery, "battery_millivolts",
                                report->battery_millivolts);
    if (report->battery_percent == UINT8_MAX)
        cJSON_AddNullToObject(battery, "battery_percent");
    else
        cJSON_AddNumberToObject(battery, "battery_percent", report->battery_percent);
    cJSON_AddNumberToObject(battery, "age_ms", (double)(age_us / 1000U));
    cJSON_AddNumberToObject(battery, "sequence", report->sequence);
    cJSON_AddItemToObject(node_json, "battery_report", battery);
}

static const char *management_stage_name(uint8_t stage, uint64_t age_us)
{
    if (stage == TECLA_LOCAL_MANAGEMENT_WAITING_NODE_ACK &&
        age_us >= TECLA_MANAGEMENT_ACK_TIMEOUT_US) return "SIN_RESPUESTA";
    switch (stage) {
    case TECLA_LOCAL_MANAGEMENT_WAITING_NODE_ACK: return "ESPERANDO_ACK_DEL_NODO";
    case TECLA_LOCAL_MANAGEMENT_NODE_ACKNOWLEDGED: return "NODO_CONFIRMÓ_INSTRUCCION";
    case TECLA_LOCAL_MANAGEMENT_NODE_REJECTED: return "NODO_RECHAZÓ_INSTRUCCION";
    case TECLA_LOCAL_MANAGEMENT_SAMPLE_RECEIVED: return "LECTURA_RECIBIDA";
    case TECLA_LOCAL_MANAGEMENT_TX_FAILED: return "NO_SE_PUDO_ENVIAR";
    case TECLA_LOCAL_MANAGEMENT_SAMPLE_BUFFER_FULL:
        return "LECTURA_RECIBIDA_PERO_COLA_LLENA";
    default: return "SIN_ESTADO";
    }
}

static const char *management_reason_name(uint8_t reason)
{
    switch (reason) {
    case TECLA_WIRE_V3_REASON_NONE: return "Sin motivo adicional";
    case TECLA_WIRE_V3_REASON_SAMPLE_NOT_DUE: return "Todavía no corresponde medir";
    case TECLA_WIRE_V3_REASON_NODE_INACTIVE: return "Nodo inactivo";
    case TECLA_WIRE_V3_REASON_NODE_MAINTENANCE: return "Nodo en mantenimiento";
    case TECLA_WIRE_V3_REASON_UNSUPPORTED_ACTION: return "Instrucción no compatible";
    case TECLA_WIRE_V3_REASON_INVALID_NODE_MODE: return "Modo del nodo no compatible";
    case TECLA_WIRE_V3_REASON_NO_ENABLED_SENSORS:
        return "No hay sensores activos para medir";
    case TECLA_LOCAL_MANAGEMENT_REASON_RAW_BUFFER_FULL:
        return "La cola temporal está llena; la lectura no quedó guardada para envío central";
    default: return "Motivo no reconocido";
    }
}

static void add_management_to_json(cJSON *node_json,
                                   const tecla_gateway_local_management_t *status,
                                   uint64_t now_us)
{
    if (status == NULL || !status->valid) {
        cJSON_AddNullToObject(node_json, "management");
        return;
    }
    cJSON *management = cJSON_CreateObject();
    if (management == NULL) return;
    const uint64_t age_us = now_us >= status->updated_monotonic_us
        ? now_us - status->updated_monotonic_us : 0U;
    cJSON_AddNumberToObject(management, "wake_seq", status->wake_seq);
    cJSON_AddStringToObject(management, "action",
        status->action == TECLA_WIRE_V3_SAMPLE_REQUEST ? "SOLICITAR_LECTURA" : "NO_MEDIR");
    cJSON_AddStringToObject(management, "stage",
        management_stage_name(status->stage, age_us));
    cJSON_AddNumberToObject(management, "reason_code", status->reason);
    cJSON_AddStringToObject(management, "reason", management_reason_name(status->reason));
    cJSON_AddNumberToObject(management, "age_ms", (double)(age_us / 1000U));
    cJSON_AddItemToObject(node_json, "management", management);
}

static void add_capabilities_to_json(cJSON *node_json, uint8_t node_index,
                                     uint64_t now_us)
{
    if (node_index >= TECLA_LOCAL_SERVER_MAX_NODES || !s_node_capability_valid[node_index]) {
        cJSON_AddNullToObject(node_json, "firmware_capabilities");
        return;
    }
    cJSON *root = cJSON_CreateObject();
    cJSON *slots = cJSON_CreateArray();
    if (root == NULL || slots == NULL) {
        cJSON_Delete(root);
        cJSON_Delete(slots);
        return;
    }
    const uint64_t captured = s_node_capability_received_us[node_index];
    cJSON_AddNumberToObject(root, "sequence", s_node_capability_sequences[node_index]);
    cJSON_AddNumberToObject(root, "age_ms",
        (double)((now_us >= captured ? now_us - captured : 0U) / 1000U));
    cJSON_AddStringToObject(root, "meaning",
        "Capacidades declaradas por el firmware; no comprueban que el sensor esté conectado físicamente.");
    for (uint8_t i = 0U; i < s_node_capability_counts[node_index]; ++i) {
        const tecla_gateway_local_capability_t *source =
            &s_node_capabilities[node_index][i];
        cJSON *slot = cJSON_CreateObject();
        cJSON *measurements = cJSON_CreateArray();
        if (slot == NULL || measurements == NULL) {
            cJSON_Delete(slot);
            cJSON_Delete(measurements);
            continue;
        }
        cJSON_AddNumberToObject(slot, "slot_code", source->slot_code);
        for (uint8_t j = 0U; j < source->measurement_count; ++j)
            cJSON_AddItemToArray(measurements,
                cJSON_CreateNumber(source->measurement_codes[j]));
        cJSON_AddItemToObject(slot, "measurement_codes", measurements);
        cJSON_AddItemToArray(slots, slot);
    }
    cJSON_AddItemToObject(root, "slots", slots);
    cJSON_AddItemToObject(node_json, "firmware_capabilities", root);
}

static void add_manifest_inventory_to_json(cJSON *node_json, uint8_t node_index)
{
    if (node_index >= TECLA_LOCAL_SERVER_MAX_NODES || !s_manifest_node_valid[node_index]) {
        cJSON_AddNullToObject(node_json, "server_manifest");
        return;
    }
    const tecla_gateway_local_manifest_node_t *source = &s_manifest_nodes[node_index];
    cJSON *root = cJSON_CreateObject();
    cJSON *sensors = cJSON_CreateArray();
    if (root == NULL || sensors == NULL) {
        cJSON_Delete(root);
        cJSON_Delete(sensors);
        return;
    }
    cJSON_AddStringToObject(root, "administrative_state", source->administrative_state);
    cJSON_AddNumberToObject(root, "sample_interval_seconds", source->sample_interval_seconds);
    cJSON_AddNumberToObject(root, "management_poll_interval_seconds",
                            source->management_poll_interval_seconds);
    for (uint8_t i = 0U; i < source->sensor_count; ++i) {
        const tecla_gateway_local_manifest_sensor_t *entry = &source->sensors[i];
        cJSON *sensor = cJSON_CreateObject();
        if (sensor == NULL) continue;
        cJSON_AddNumberToObject(sensor, "sensor_id", entry->sensor_id);
        if (entry->wire_slot_code == 0U)
            cJSON_AddNullToObject(sensor, "wire_slot_code");
        else
            cJSON_AddNumberToObject(sensor, "wire_slot_code", entry->wire_slot_code);
        cJSON_AddStringToObject(sensor, "sensor_firmware_id", entry->sensor_firmware_id);
        cJSON_AddStringToObject(sensor, "administrative_state", entry->administrative_state);
        cJSON_AddItemToArray(sensors, sensor);
    }
    cJSON_AddItemToObject(root, "sensors", sensors);
    cJSON_AddItemToObject(node_json, "server_manifest", root);
}

static esp_err_t nodes_handler(httpd_req_t *request)
{
    if (tecla_gateway_local_server_get_battery_cadence_config(&s_page_cadence_config) != ESP_OK)
        tecla_battery_cadence_get_default_config(&s_page_cadence_config);
    if (s_monitor_mutex == NULL ||
        xSemaphoreTake(s_monitor_mutex, pdMS_TO_TICKS(100)) != pdTRUE) {
        httpd_resp_set_status(request, "503 Service Unavailable");
        return httpd_resp_sendstr(request, "diagnostics busy");
    }
    const uint64_t now_us = (uint64_t)esp_timer_get_time();
    cJSON *root = cJSON_CreateObject();
    cJSON *nodes = cJSON_CreateArray();
    if (root == NULL || nodes == NULL) {
        cJSON_Delete(root);
        cJSON_Delete(nodes);
        xSemaphoreGive(s_monitor_mutex);
        return ESP_ERR_NO_MEM;
    }
    cJSON_AddStringToObject(root, "registry_source", registry_source_name(s_registry_source));
    cJSON_AddNumberToObject(root, "registered_count", s_node_count);
    cJSON_AddStringToObject(root, "report_semantics",
        "La edad indica cuándo recibió el gateway el último paquete; no confirma conexión continua.");
    cJSON *queue_metrics = cJSON_CreateObject();
    if (queue_metrics != NULL) {
        cJSON_AddNumberToObject(queue_metrics, "radio_rx_dropped",
            __atomic_load_n(&s_radio_rx_dropped, __ATOMIC_RELAXED));
        cJSON_AddNumberToObject(queue_metrics, "telemetry_pending",
            __atomic_load_n(&s_telemetry_pending, __ATOMIC_RELAXED));
        cJSON_AddNumberToObject(queue_metrics, "telemetry_capacity",
            __atomic_load_n(&s_telemetry_capacity, __ATOMIC_RELAXED));
        cJSON_AddNumberToObject(queue_metrics, "telemetry_evicted",
            __atomic_load_n(&s_telemetry_evicted, __ATOMIC_RELAXED));
        cJSON_AddItemToObject(root, "queue_metrics", queue_metrics);
    }
    for (uint8_t i = 0U; i < s_node_count; ++i) {
        const tecla_gateway_local_node_binding_t *binding = &s_nodes[i];
        cJSON *node = cJSON_CreateObject();
        if (node == NULL) continue;
        cJSON_AddNumberToObject(node, "firmware_node_id", binding->firmware_node_id);
        cJSON_AddBoolToObject(node, "registered", true);
        if (binding->has_mac) {
            char mac_text[18];
            (void)snprintf(mac_text, sizeof(mac_text), "%02X:%02X:%02X:%02X:%02X:%02X",
                binding->mac[0], binding->mac[1], binding->mac[2],
                binding->mac[3], binding->mac[4], binding->mac[5]);
            cJSON_AddStringToObject(node, "mac_address", mac_text);
        } else {
            cJSON_AddNullToObject(node, "mac_address");
        }
        add_rssi_to_json(node, i, now_us);
        add_report_to_json(node, &s_node_reports[i], now_us);
        // CORRIENTE_DIRECTA en el manifiesto: no se expone la lectura del ADC de
        // batería; la página muestra "Corriente directa".
        const bool fixed_power = s_manifest_node_valid[i] && s_manifest_nodes[i].fixed_power;
        if (fixed_power) {
            cJSON_AddNullToObject(node, "battery_report");
            cJSON *last = cJSON_GetObjectItemCaseSensitive(node, "last_report");
            if (cJSON_IsObject(last))
                cJSON_ReplaceItemInObjectCaseSensitive(last, "battery_percent",
                    cJSON_CreateNull());
        } else {
            add_battery_report_to_json(node, &s_node_battery_reports[i], now_us);
        }
        cJSON_AddBoolToObject(node, "fixed_power", fixed_power);
        add_capabilities_to_json(node, i, now_us);
        add_manifest_inventory_to_json(node, i);
        add_management_to_json(node, &s_node_management[i], now_us);
        cJSON_AddItemToArray(nodes, node);
    }
    cJSON_AddItemToObject(root, "nodes", nodes);
    xSemaphoreGive(s_monitor_mutex);

    char *body = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    if (body == NULL) return ESP_ERR_NO_MEM;
    httpd_resp_set_type(request, "application/json; charset=utf-8");
    httpd_resp_set_hdr(request, "Cache-Control", "no-store");
    const esp_err_t err = httpd_resp_send(request, body, HTTPD_RESP_USE_STRLEN);
    cJSON_free(body);
    return err;
}

static void hash_prefix_hex(const uint8_t hash[32], char out[9])
{
    static const char hex[] = "0123456789abcdef";
    for (size_t i = 0U; i < 4U; ++i) {
        out[i * 2U] = hex[hash[i] >> 4];
        out[i * 2U + 1U] = hex[hash[i] & 0x0fU];
    }
    out[8] = '\0';
}

static esp_err_t local_readings_handler(httpd_req_t *request)
{
    uint8_t reading_count = 0U;
    uint32_t duplicate_count = 0U;
    uint32_t conflicting_count = 0U;
    uint32_t evicted_oldest_count = 0U;
    uint32_t filtered_count = 0U;
    uint64_t retention_seconds = 0U;
    const uint64_t now_us = (uint64_t)esp_timer_get_time();
    const bool active = s_local_telemetry_cache != NULL;
    if (active) {
        if (s_monitor_mutex == NULL ||
            xSemaphoreTake(s_monitor_mutex, pdMS_TO_TICKS(100)) != pdTRUE) {
            httpd_resp_set_status(request, "503 Service Unavailable");
            return httpd_resp_sendstr(request, "diagnostics busy");
        }
        const tecla_gateway_cache_status_t status =
            tecla_gateway_telemetry_cache_snapshot(s_local_telemetry_cache,
                now_us, s_local_telemetry_snapshot,
                TECLA_GATEWAY_TELEMETRY_CACHE_CAPACITY, &reading_count);
        duplicate_count = s_local_telemetry_cache->duplicate_count;
        conflicting_count = s_local_telemetry_cache->conflicting_count;
        evicted_oldest_count = s_local_telemetry_cache->evicted_oldest_count;
        filtered_count = s_local_telemetry_cache->filtered_count;
        retention_seconds = s_local_telemetry_cache->retention_us / UINT64_C(1000000);
        xSemaphoreGive(s_monitor_mutex);
        if (status != TECLA_CACHE_OK) return ESP_FAIL;
    }

    httpd_resp_set_type(request, "application/json; charset=utf-8");
    httpd_resp_set_hdr(request, "Cache-Control", "no-store");
    char prefix[512];
    const int prefix_len = snprintf(prefix, sizeof(prefix),
        "{\"kind\":\"gateway_local_diagnostic_samples\",\"active\":%s,"
        "\"capacity\":%u,\"retention_seconds\":%llu,"
        "\"durability\":\"volatile_ram_lost_on_gateway_restart\","
        "\"cache_stats\":{\"count\":%u,\"duplicate_count\":%lu,"
        "\"conflicting_count\":%lu,\"evicted_oldest_count\":%lu,"
        "\"filtered_count\":%lu},\"readings\":[",
        active ? "true" : "false", TECLA_GATEWAY_TELEMETRY_CACHE_CAPACITY,
        (unsigned long long)retention_seconds, (unsigned)reading_count,
        (unsigned long)duplicate_count,
        (unsigned long)conflicting_count, (unsigned long)evicted_oldest_count,
        (unsigned long)filtered_count);
    if (prefix_len < 0 || (size_t)prefix_len >= sizeof(prefix) ||
        httpd_resp_send_chunk(request, prefix, prefix_len) != ESP_OK) return ESP_FAIL;
    char row[384];
    for (uint8_t i = 0U; i < reading_count; ++i) {
        const tecla_gateway_cached_maintenance_reading_t *reading = &s_local_telemetry_snapshot[i];
        char manifest_prefix[9];
        char assignment_prefix[9];
        hash_prefix_hex(reading->manifest_revision, manifest_prefix);
        hash_prefix_hex(reading->assignment_revision, assignment_prefix);
        const uint64_t age_s = now_us >= reading->captured_monotonic_us
            ? (now_us - reading->captured_monotonic_us) / UINT64_C(1000000) : 0U;
        const int written = snprintf(row, sizeof(row),
            "%s{\"firmware_node_id\":%lu,\"sensor_id\":%lu,\"seq\":%lu,"
            "\"node_mode\":%u,\"sensor_state\":%u,"
            "\"slot_code\":%u,\"measurement_code\":%u,\"sensor_health\":%u,"
            "\"value\":%.7g,\"age_seconds\":%llu,"
            "\"manifest_revision_prefix\":\"%s\","
            "\"assignment_revision_prefix\":\"%s\"}",
            i == 0U ? "" : ",", (unsigned long)reading->firmware_node_id,
            (unsigned long)reading->sensor_id, (unsigned long)reading->seq,
            (unsigned)reading->node_mode, (unsigned)reading->sensor_state,
            (unsigned)reading->slot_code, (unsigned)reading->measurement_code,
            (unsigned)reading->sensor_health, (double)reading->value,
            (unsigned long long)age_s, manifest_prefix, assignment_prefix);
        if (written < 0 || (size_t)written >= sizeof(row) ||
            httpd_resp_send_chunk(request, row, written) != ESP_OK) return ESP_FAIL;
    }
    if (httpd_resp_sendstr_chunk(request, "]}") != ESP_OK) return ESP_FAIL;
    return httpd_resp_sendstr_chunk(request, NULL);
}

static esp_err_t averages_handler(httpd_req_t *request)
{
    uint16_t average_count = 0U;
    uint64_t now_us = (uint64_t)esp_timer_get_time();
    uint32_t duplicate_frames = 0U;
    uint32_t conflicting_frames = 0U;
    uint32_t evicted_samples = 0U;
    uint32_t dedupe_evictions = 0U;
    uint32_t dropped_series = 0U;
    if (s_average_cache != NULL && s_average_mutex != NULL) {
        if (xSemaphoreTake(s_average_mutex, pdMS_TO_TICKS(100)) != pdTRUE) {
            httpd_resp_set_status(request, "503 Service Unavailable");
            return httpd_resp_sendstr(request, "diagnostics busy");
        }
        const tecla_gateway_average_status_t status =
            tecla_gateway_reading_average_snapshot(s_average_cache, now_us,
                s_average_snapshot, TECLA_GATEWAY_AVERAGE_MAX_SERIES,
                &average_count);
        duplicate_frames = s_average_cache->duplicate_frames;
        conflicting_frames = s_average_cache->conflicting_frames;
        evicted_samples = s_average_cache->evicted_samples;
        dedupe_evictions = s_average_cache->dedupe_evictions;
        dropped_series = s_average_cache->dropped_series;
        xSemaphoreGive(s_average_mutex);
        if (status != TECLA_AVERAGE_OK) return ESP_FAIL;
    }

    httpd_resp_set_type(request, "application/json; charset=utf-8");
    const bool active = s_average_cache != NULL;
    char prefix[512];
    const int prefix_len = snprintf(prefix, sizeof(prefix),
        "{\"kind\":\"gateway_ram_trimmed_mean\",\"window_policy\":\"reported_sample_intervals\","
        "\"target_sample_count\":%u,\"max_samples_per_series\":%u,"
        "\"trim_extremes_min_samples\":%u,\"retention_cadences\":%u,"
        "\"durability\":\"volatile_ram_lost_on_gateway_restart\","
        "\"active\":%s,\"cache_stats\":{\"duplicate_frames\":%lu,"
        "\"conflicting_frames\":%lu,\"evicted_samples\":%lu,\"dedupe_evictions\":%lu,"
        "\"dropped_series\":%lu},"
        "\"averages\":[", (unsigned)TECLA_GATEWAY_AVERAGE_TARGET_SAMPLES,
        (unsigned)TECLA_GATEWAY_AVERAGE_MAX_PER_SERIES,
        (unsigned)TECLA_GATEWAY_AVERAGE_TRIM_MIN_SAMPLES,
        (unsigned)TECLA_GATEWAY_AVERAGE_RETENTION_INTERVALS,
        active ? "true" : "false",
        (unsigned long)duplicate_frames, (unsigned long)conflicting_frames,
        (unsigned long)evicted_samples, (unsigned long)dedupe_evictions,
        (unsigned long)dropped_series);
    if (prefix_len < 0 || (size_t)prefix_len >= sizeof(prefix) ||
        httpd_resp_send_chunk(request, prefix, prefix_len) != ESP_OK) return ESP_FAIL;
    if (!active) {
        if (httpd_resp_sendstr_chunk(request, "]}") != ESP_OK) return ESP_FAIL;
        return httpd_resp_sendstr_chunk(request, NULL);
    }

    char row[512];
    for (uint16_t i = 0U; i < average_count; ++i) {
        const tecla_gateway_reading_average_t *average = &s_average_snapshot[i];
        char manifest_prefix[9];
        char assignment_prefix[9];
        hash_prefix_hex(average->manifest_revision, manifest_prefix);
        hash_prefix_hex(average->assignment_revision, assignment_prefix);
        const uint32_t start_age_s = now_us >= average->window_start_monotonic_us
            ? (uint32_t)((now_us - average->window_start_monotonic_us) / UINT64_C(1000000)) : 0U;
        const uint32_t end_age_s = now_us >= average->window_end_monotonic_us
            ? (uint32_t)((now_us - average->window_end_monotonic_us) / UINT64_C(1000000)) : 0U;
        char mean[32];
        if (average->ready) {
            const int mean_len = snprintf(mean, sizeof(mean), "%.6f", (double)average->average);
            if (mean_len < 0 || (size_t)mean_len >= sizeof(mean)) return ESP_FAIL;
        } else {
            memcpy(mean, "null", sizeof("null"));
        }
        const int written = snprintf(row, sizeof(row),
            "%s{\"firmware_node_id\":%lu,\"slot_code\":%u,\"measurement_code\":%u,"
            "\"mean\":%s,\"sample_count\":%u,\"sample_count_used\":%u,"
            "\"sample_count_excluded\":%u,\"retention_seconds\":%lu,"
            "\"ready\":%s,\"target_reached\":%s,"
            "\"window_start_age_seconds\":%lu,\"window_end_age_seconds\":%lu,"
            "\"manifest_revision_prefix\":\"%s\",\"assignment_revision_prefix\":\"%s\"}",
            i == 0U ? "" : ",", (unsigned long)average->firmware_node_id,
            (unsigned)average->slot_code, (unsigned)average->measurement_code,
            mean, (unsigned)average->sample_count,
            (unsigned)average->sample_count_used,
            (unsigned)average->sample_count_excluded,
            (unsigned long)average->retention_seconds,
            average->ready ? "true" : "false",
            average->target_reached ? "true" : "false",
            (unsigned long)start_age_s, (unsigned long)end_age_s,
            manifest_prefix, assignment_prefix);
        if (written < 0 || (size_t)written >= sizeof(row)) return ESP_FAIL;
        if (httpd_resp_sendstr_chunk(request, row) != ESP_OK) return ESP_FAIL;
    }
    if (httpd_resp_sendstr_chunk(request, "]}") != ESP_OK) return ESP_FAIL;
    return httpd_resp_sendstr_chunk(request, NULL);
}

esp_err_t tecla_gateway_local_server_start(tecla_rssi_monitor_t *monitor,
                                           SemaphoreHandle_t monitor_mutex,
                                           tecla_gateway_reading_average_cache_t *average_cache,
                                           tecla_gateway_telemetry_cache_t *local_telemetry_cache,
                                           const uint32_t *firmware_node_ids,
                                           uint8_t node_count,
                                           const tecla_gateway_network_settings_t *network_settings)
{
    if (monitor == NULL || monitor_mutex == NULL ||
        (node_count != 0U && firmware_node_ids == NULL) ||
        node_count > TECLA_LOCAL_SERVER_MAX_NODES || network_settings == NULL ||
        !tecla_gateway_network_settings_valid(network_settings)) {
        return ESP_ERR_INVALID_ARG;
    }
    if (s_server != NULL) return ESP_OK;
    s_monitor = monitor;
    s_monitor_mutex = monitor_mutex;
    s_average_cache = average_cache;
    s_average_mutex = monitor_mutex;
    s_local_telemetry_cache = local_telemetry_cache;
    s_network_settings = *network_settings;
    tecla_battery_cadence_get_default_config(&s_battery_cadence_config);
    {
        tecla_battery_cadence_config_t stored = {0};
        const esp_err_t cadence_err = cadence_config_nvs_load(&stored);
        if (cadence_err == ESP_OK) {
            s_battery_cadence_config = stored;
            ESP_LOGI(TAG, "Cadencia local cargada de NVS: alta %lu s, corriente directa %lu s, sin batería válida %lu s",
                (unsigned long)stored.high_interval_seconds,
                (unsigned long)stored.fixed_power_interval_seconds,
                (unsigned long)stored.no_battery_interval_seconds);
        } else if (cadence_err != ESP_ERR_NVS_NOT_FOUND) {
            ESP_LOGW(TAG, "Cadencia en NVS no válida (%s); se usan valores por defecto",
                esp_err_to_name(cadence_err));
        }
    }
    s_network_mutex = xSemaphoreCreateMutex();
    if (s_network_mutex == NULL) return ESP_ERR_NO_MEM;
    memset(s_nodes, 0, sizeof(s_nodes));
    memset(s_node_reports, 0, sizeof(s_node_reports));
    memset(s_node_capabilities, 0, sizeof(s_node_capabilities));
    memset(s_node_capability_counts, 0, sizeof(s_node_capability_counts));
    memset(s_node_capability_boot_ids, 0, sizeof(s_node_capability_boot_ids));
    memset(s_node_capability_sequences, 0, sizeof(s_node_capability_sequences));
    memset(s_node_capability_received_us, 0, sizeof(s_node_capability_received_us));
    memset(s_node_capability_valid, 0, sizeof(s_node_capability_valid));
    memset(s_node_management, 0, sizeof(s_node_management));
    for (uint8_t i = 0U; i < node_count; ++i)
        s_nodes[i].firmware_node_id = firmware_node_ids[i];
    s_registry_source = TECLA_LOCAL_REGISTRY_COMPILED_FALLBACK;
    s_node_count = node_count;

    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    /* 10 rutas actuales entre panel, lecturas, red, escaneo y batería; deja margen. */
    config.max_uri_handlers = 16U;
    esp_err_t err = httpd_start(&s_server, &config);
    if (err != ESP_OK) return err;
    const httpd_uri_t page = {.uri = "/", .method = HTTP_GET, .handler = page_handler};
    const httpd_uri_t nodes = {.uri = "/api/nodes", .method = HTTP_GET, .handler = nodes_handler};
    const httpd_uri_t averages = {.uri = "/api/averages", .method = HTTP_GET, .handler = averages_handler};
    const httpd_uri_t local_readings = {.uri = "/api/local-readings", .method = HTTP_GET,
                                        .handler = local_readings_handler};
    const httpd_uri_t network_get = {.uri = "/api/config/network", .method = HTTP_GET,
                                     .handler = network_config_get_handler};
    const httpd_uri_t network_post = {.uri = "/api/config/network", .method = HTTP_POST,
                                      .handler = network_config_post_handler};
    const httpd_uri_t wifi_scan_get = {.uri = "/api/config/wifi-scan", .method = HTTP_GET,
                                       .handler = wifi_scan_get_handler};
    const httpd_uri_t wifi_scan_post = {.uri = "/api/config/wifi-scan", .method = HTTP_POST,
                                        .handler = wifi_scan_post_handler};
    const httpd_uri_t battery_get = {.uri = "/api/config/battery", .method = HTTP_GET,
                                     .handler = battery_config_get_handler};
    const httpd_uri_t ap_get = {.uri = "/api/config/ap", .method = HTTP_GET,
        .handler = ap_config_get_handler};
    const httpd_uri_t ap_post = {.uri = "/api/config/ap", .method = HTTP_POST,
        .handler = ap_config_post_handler};
    const httpd_uri_t battery_post = {.uri = "/api/config/battery", .method = HTTP_POST,
                                      .handler = battery_config_post_handler};
    const httpd_uri_t unregistered_get = {.uri = "/api/unregistered", .method = HTTP_GET,
                                          .handler = unregistered_get_handler};
    err = httpd_register_uri_handler(s_server, &page);
    if (err == ESP_OK) err = httpd_register_uri_handler(s_server, &nodes);
    if (err == ESP_OK) err = httpd_register_uri_handler(s_server, &averages);
    if (err == ESP_OK) err = httpd_register_uri_handler(s_server, &local_readings);
    if (err == ESP_OK) err = httpd_register_uri_handler(s_server, &network_get);
    if (err == ESP_OK) err = httpd_register_uri_handler(s_server, &network_post);
    if (err == ESP_OK) err = httpd_register_uri_handler(s_server, &wifi_scan_get);
    if (err == ESP_OK) err = httpd_register_uri_handler(s_server, &wifi_scan_post);
    if (err == ESP_OK) err = httpd_register_uri_handler(s_server, &battery_get);
    if (err == ESP_OK) err = httpd_register_uri_handler(s_server, &battery_post);
    if (err == ESP_OK) err = httpd_register_uri_handler(s_server, &ap_get);
    if (err == ESP_OK) err = httpd_register_uri_handler(s_server, &ap_post);
    if (err == ESP_OK) err = httpd_register_uri_handler(s_server, &unregistered_get);
    if (err != ESP_OK) {
        httpd_stop(s_server);
        s_server = NULL;
    }
    return err;
}

static bool local_mac_is_unicast(const uint8_t mac[TECLA_LOCAL_SERVER_MAC_BYTES])
{
    uint8_t any = 0U;
    for (size_t i = 0U; i < TECLA_LOCAL_SERVER_MAC_BYTES; ++i) any |= mac[i];
    return any != 0U && (mac[0] & 1U) == 0U;
}

esp_err_t tecla_gateway_local_server_update_node_registry(
    const tecla_gateway_local_node_binding_t *nodes, uint8_t node_count,
    tecla_gateway_local_registry_source_t source)
{
    if ((node_count != 0U && nodes == NULL) ||
        node_count > TECLA_LOCAL_SERVER_MAX_NODES ||
        source > TECLA_LOCAL_REGISTRY_TEST_FIXTURE ||
        s_monitor_mutex == NULL) return ESP_ERR_INVALID_ARG;
    for (uint8_t i = 0U; i < node_count; ++i) {
        if (nodes[i].firmware_node_id == 0U ||
            (nodes[i].has_mac && !local_mac_is_unicast(nodes[i].mac)))
            return ESP_ERR_INVALID_ARG;
        for (uint8_t j = 0U; j < i; ++j) {
            if (nodes[i].firmware_node_id == nodes[j].firmware_node_id ||
                (nodes[i].has_mac && nodes[j].has_mac &&
                 memcmp(nodes[i].mac, nodes[j].mac, TECLA_LOCAL_SERVER_MAC_BYTES) == 0))
                return ESP_ERR_INVALID_ARG;
        }
    }
    if (xSemaphoreTake(s_monitor_mutex, pdMS_TO_TICKS(100)) != pdTRUE)
        return ESP_ERR_TIMEOUT;

    typedef struct {
        tecla_gateway_local_node_report_t reports[TECLA_LOCAL_SERVER_MAX_NODES];
        tecla_gateway_local_battery_report_t battery_reports[TECLA_LOCAL_SERVER_MAX_NODES];
        tecla_gateway_local_node_binding_t nodes[TECLA_LOCAL_SERVER_MAX_NODES];
        tecla_gateway_local_capability_t capabilities[TECLA_LOCAL_SERVER_MAX_NODES]
            [TECLA_LOCAL_SERVER_MAX_CAPABILITIES];
        uint8_t capability_counts[TECLA_LOCAL_SERVER_MAX_NODES];
        uint8_t capability_boot_ids[TECLA_LOCAL_SERVER_MAX_NODES][16];
        uint32_t capability_sequences[TECLA_LOCAL_SERVER_MAX_NODES];
        uint64_t capability_received_us[TECLA_LOCAL_SERVER_MAX_NODES];
        bool capability_valid[TECLA_LOCAL_SERVER_MAX_NODES];
        tecla_gateway_local_management_t management[TECLA_LOCAL_SERVER_MAX_NODES];
        tecla_gateway_local_manifest_node_t manifest_nodes[TECLA_LOCAL_SERVER_MAX_NODES];
        bool manifest_valid[TECLA_LOCAL_SERVER_MAX_NODES];
    } registry_backup_t;
    registry_backup_t *previous = calloc(1U, sizeof(*previous));
    if (previous == NULL) {
        xSemaphoreGive(s_monitor_mutex);
        return ESP_ERR_NO_MEM;
    }
    const uint8_t previous_count = s_node_count;
    memcpy(previous->reports, s_node_reports, sizeof(previous->reports));
    memcpy(previous->battery_reports, s_node_battery_reports,
           sizeof(previous->battery_reports));
    memcpy(previous->nodes, s_nodes, sizeof(previous->nodes));
    memcpy(previous->capabilities, s_node_capabilities, sizeof(previous->capabilities));
    memcpy(previous->capability_counts, s_node_capability_counts,
           sizeof(previous->capability_counts));
    memcpy(previous->capability_boot_ids, s_node_capability_boot_ids,
           sizeof(previous->capability_boot_ids));
    memcpy(previous->capability_sequences, s_node_capability_sequences,
           sizeof(previous->capability_sequences));
    memcpy(previous->capability_received_us, s_node_capability_received_us,
           sizeof(previous->capability_received_us));
    memcpy(previous->capability_valid, s_node_capability_valid,
           sizeof(previous->capability_valid));
    memcpy(previous->management, s_node_management, sizeof(previous->management));
    memcpy(previous->manifest_nodes, s_manifest_nodes, sizeof(previous->manifest_nodes));
    memcpy(previous->manifest_valid, s_manifest_node_valid, sizeof(previous->manifest_valid));
    memset(s_nodes, 0, sizeof(s_nodes));
    memset(s_node_reports, 0, sizeof(s_node_reports));
    memset(s_node_battery_reports, 0, sizeof(s_node_battery_reports));
    memset(s_node_capabilities, 0, sizeof(s_node_capabilities));
    memset(s_node_capability_counts, 0, sizeof(s_node_capability_counts));
    memset(s_node_capability_boot_ids, 0, sizeof(s_node_capability_boot_ids));
    memset(s_node_capability_sequences, 0, sizeof(s_node_capability_sequences));
    memset(s_node_capability_received_us, 0, sizeof(s_node_capability_received_us));
    memset(s_node_capability_valid, 0, sizeof(s_node_capability_valid));
    memset(s_manifest_nodes, 0, sizeof(s_manifest_nodes));
    memset(s_manifest_node_valid, 0, sizeof(s_manifest_node_valid));
    memset(s_node_management, 0, sizeof(s_node_management));
    for (uint8_t i = 0U; i < node_count; ++i) {
        s_nodes[i] = nodes[i];
        for (uint8_t j = 0U; j < previous_count; ++j) {
            if (previous->nodes[j].firmware_node_id == nodes[i].firmware_node_id &&
                previous->nodes[j].has_mac == nodes[i].has_mac &&
                (!nodes[i].has_mac || memcmp(previous->nodes[j].mac, nodes[i].mac,
                    TECLA_LOCAL_SERVER_MAC_BYTES) == 0)) {
                s_node_reports[i] = previous->reports[j];
                s_node_battery_reports[i] = previous->battery_reports[j];
                memcpy(s_node_capabilities[i], previous->capabilities[j],
                       sizeof(s_node_capabilities[i]));
                s_node_capability_counts[i] = previous->capability_counts[j];
                memcpy(s_node_capability_boot_ids[i], previous->capability_boot_ids[j], 16U);
                s_node_capability_sequences[i] = previous->capability_sequences[j];
                s_node_capability_received_us[i] = previous->capability_received_us[j];
                s_node_capability_valid[i] = previous->capability_valid[j];
                s_node_management[i] = previous->management[j];
                if (source == TECLA_LOCAL_REGISTRY_API_CURRENT &&
                    previous->manifest_valid[j]) {
                    s_manifest_nodes[i] = previous->manifest_nodes[j];
                    s_manifest_node_valid[i] = true;
                }
                break;
            }
        }
    }
    s_node_count = node_count;
    s_registry_source = source;
    free(previous);
    xSemaphoreGive(s_monitor_mutex);
    return ESP_OK;
}

static bool manifest_text_valid(const char *text, size_t capacity)
{
    if (text == NULL || text[0] == '\0') return false;
    return memchr(text, '\0', capacity) != NULL;
}

esp_err_t tecla_gateway_local_server_record_manifest_node(
    const tecla_gateway_local_manifest_node_t *manifest_node)
{
    if (manifest_node == NULL || manifest_node->firmware_node_id == 0U ||
        manifest_node->sample_interval_seconds == 0U ||
        manifest_node->sample_interval_seconds > 86400U ||
        manifest_node->management_poll_interval_seconds < 60U ||
        manifest_node->management_poll_interval_seconds > 86400U ||
        manifest_node->sensor_count > TECLA_LOCAL_SERVER_MAX_ASSIGNED_SENSORS ||
        !manifest_text_valid(manifest_node->administrative_state,
                             sizeof(manifest_node->administrative_state)))
        return ESP_ERR_INVALID_ARG;
    for (uint8_t i = 0U; i < manifest_node->sensor_count; ++i) {
        const tecla_gateway_local_manifest_sensor_t *sensor = &manifest_node->sensors[i];
        if (sensor->sensor_id == 0U ||
            !manifest_text_valid(sensor->sensor_firmware_id,
                                 sizeof(sensor->sensor_firmware_id)) ||
            !manifest_text_valid(sensor->administrative_state,
                                 sizeof(sensor->administrative_state)) ||
            (sensor->wire_slot_code != 0U && sensor->wire_slot_code == UINT8_MAX))
            return ESP_ERR_INVALID_ARG;
        for (uint8_t j = 0U; j < i; ++j) {
            const tecla_gateway_local_manifest_sensor_t *prior =
                &manifest_node->sensors[j];
            if (prior->sensor_id == sensor->sensor_id ||
                (sensor->wire_slot_code != 0U &&
                 prior->wire_slot_code == sensor->wire_slot_code))
                return ESP_ERR_INVALID_ARG;
        }
    }
    if (s_monitor_mutex == NULL ||
        xSemaphoreTake(s_monitor_mutex, pdMS_TO_TICKS(100)) != pdTRUE)
        return ESP_ERR_TIMEOUT;
    const int index = local_node_index(manifest_node->firmware_node_id);
    if (index < 0) {
        xSemaphoreGive(s_monitor_mutex);
        return ESP_ERR_NOT_FOUND;
    }
    s_manifest_nodes[index] = *manifest_node;
    s_manifest_node_valid[index] = true;
    xSemaphoreGive(s_monitor_mutex);
    return ESP_OK;
}

bool tecla_gateway_local_server_node_has_fixed_power(uint32_t firmware_node_id)
{
    if (firmware_node_id == 0U || s_monitor_mutex == NULL ||
        xSemaphoreTake(s_monitor_mutex, pdMS_TO_TICKS(100)) != pdTRUE)
        return false;
    const int index = local_node_index(firmware_node_id);
    const bool fixed = index >= 0 && s_manifest_node_valid[index] &&
        s_manifest_nodes[index].fixed_power;
    xSemaphoreGive(s_monitor_mutex);
    return fixed;
}

static int local_node_index(uint32_t firmware_node_id)
{
    for (uint8_t i = 0U; i < s_node_count; ++i)
        if (s_nodes[i].firmware_node_id == firmware_node_id) return (int)i;
    return -1;
}

esp_err_t tecla_gateway_local_server_record_capabilities(
    uint32_t firmware_node_id, const uint8_t boot_id[16], uint32_t seq,
    const tecla_wire_v3_capabilities_t *capabilities,
    uint64_t received_monotonic_us)
{
    if (firmware_node_id == 0U || boot_id == NULL || seq == 0U ||
        seq == UINT32_MAX || capabilities == NULL ||
        capabilities->slot_count > TECLA_LOCAL_SERVER_MAX_CAPABILITIES)
        return ESP_ERR_INVALID_ARG;
    if (s_monitor_mutex == NULL ||
        xSemaphoreTake(s_monitor_mutex, pdMS_TO_TICKS(100)) != pdTRUE)
        return ESP_ERR_TIMEOUT;
    const int index = local_node_index(firmware_node_id);
    if (index < 0) {
        xSemaphoreGive(s_monitor_mutex);
        return ESP_ERR_NOT_FOUND;
    }
    if (s_node_capability_valid[index] &&
        memcmp(s_node_capability_boot_ids[index], boot_id, 16U) == 0 &&
        seq <= s_node_capability_sequences[index]) {
        xSemaphoreGive(s_monitor_mutex);
        return ESP_ERR_INVALID_STATE;
    }
    memset(s_node_capabilities[index], 0, sizeof(s_node_capabilities[index]));
    for (uint8_t i = 0U; i < capabilities->slot_count; ++i) {
        const tecla_wire_v3_capability_t *source = &capabilities->slots[i];
        if (source->slot_code == 0U || source->measurement_count == 0U ||
            source->measurement_count > TECLA_WIRE_V3_MAX_MEASUREMENTS) {
            xSemaphoreGive(s_monitor_mutex);
            return ESP_ERR_INVALID_ARG;
        }
        tecla_gateway_local_capability_t *target = &s_node_capabilities[index][i];
        target->slot_code = source->slot_code;
        target->measurement_count = source->measurement_count;
        memcpy(target->measurement_codes, source->measurement_codes,
               source->measurement_count);
    }
    s_node_capability_counts[index] = capabilities->slot_count;
    memcpy(s_node_capability_boot_ids[index], boot_id, 16U);
    s_node_capability_sequences[index] = seq;
    s_node_capability_received_us[index] = received_monotonic_us;
    s_node_capability_valid[index] = true;
    xSemaphoreGive(s_monitor_mutex);
    return ESP_OK;
}

esp_err_t tecla_gateway_local_server_record_management_instruction(
    uint32_t firmware_node_id, const uint8_t boot_id[16], uint32_t wake_seq,
    uint8_t action, uint8_t reason, bool sent, uint64_t sent_monotonic_us)
{
    if (firmware_node_id == 0U || boot_id == NULL || wake_seq == 0U ||
        wake_seq == UINT32_MAX ||
        (action != TECLA_WIRE_V3_SAMPLE_REQUEST && action != TECLA_WIRE_V3_SAMPLE_SKIP) ||
        (action == TECLA_WIRE_V3_SAMPLE_REQUEST && reason != 0U) ||
        (action == TECLA_WIRE_V3_SAMPLE_SKIP && reason == 0U))
        return ESP_ERR_INVALID_ARG;
    if (s_monitor_mutex == NULL ||
        xSemaphoreTake(s_monitor_mutex, pdMS_TO_TICKS(100)) != pdTRUE)
        return ESP_ERR_TIMEOUT;
    const int index = local_node_index(firmware_node_id);
    if (index < 0) {
        xSemaphoreGive(s_monitor_mutex);
        return ESP_ERR_NOT_FOUND;
    }
    tecla_gateway_local_management_t *status = &s_node_management[index];
    const bool same_wake = status->valid &&
        status->firmware_node_id == firmware_node_id &&
        status->wake_seq == wake_seq && status->action == action &&
        status->reason == reason && memcmp(status->boot_id, boot_id, 16U) == 0;
    if (same_wake && (status->stage == TECLA_LOCAL_MANAGEMENT_NODE_ACKNOWLEDGED ||
                      status->stage == TECLA_LOCAL_MANAGEMENT_NODE_REJECTED ||
                      status->stage == TECLA_LOCAL_MANAGEMENT_SAMPLE_RECEIVED)) {
// Un heartbeat repetido no borra una confirmación ni una lectura recibida.
        xSemaphoreGive(s_monitor_mutex);
        return ESP_OK;
    }
    if (same_wake && !sent && status->stage == TECLA_LOCAL_MANAGEMENT_WAITING_NODE_ACK) {
// Un reintento fallido no invalida un envío de radio anterior que tuvo éxito.
        xSemaphoreGive(s_monitor_mutex);
        return ESP_OK;
    }
    *status = (tecla_gateway_local_management_t){
        .valid = true,
        .firmware_node_id = firmware_node_id,
        .wake_seq = wake_seq,
        .action = action,
        .stage = sent ? TECLA_LOCAL_MANAGEMENT_WAITING_NODE_ACK
                      : TECLA_LOCAL_MANAGEMENT_TX_FAILED,
        .reason = reason,
        .updated_monotonic_us = sent_monotonic_us,
    };
    memcpy(status->boot_id, boot_id, sizeof(status->boot_id));
    xSemaphoreGive(s_monitor_mutex);
    return ESP_OK;
}

esp_err_t tecla_gateway_local_server_record_management_ack(
    uint32_t firmware_node_id, const uint8_t boot_id[16], uint32_t wake_seq,
    uint8_t action, uint8_t stage, uint8_t reason,
    uint64_t received_monotonic_us)
{
    if (firmware_node_id == 0U || boot_id == NULL || wake_seq == 0U ||
        (action != TECLA_WIRE_V3_SAMPLE_REQUEST && action != TECLA_WIRE_V3_SAMPLE_SKIP) ||
        (stage != TECLA_WIRE_V3_MANAGEMENT_ACK_RECEIVED &&
         stage != TECLA_WIRE_V3_MANAGEMENT_ACK_REJECTED)) return ESP_ERR_INVALID_ARG;
    if (s_monitor_mutex == NULL ||
        xSemaphoreTake(s_monitor_mutex, pdMS_TO_TICKS(100)) != pdTRUE)
        return ESP_ERR_TIMEOUT;
    const int index = local_node_index(firmware_node_id);
    if (index < 0) {
        xSemaphoreGive(s_monitor_mutex);
        return ESP_ERR_NOT_FOUND;
    }
    tecla_gateway_local_management_t *status = &s_node_management[index];
    if (!status->valid || status->wake_seq != wake_seq || status->action != action ||
        memcmp(status->boot_id, boot_id, sizeof(status->boot_id)) != 0) {
        xSemaphoreGive(s_monitor_mutex);
        return ESP_ERR_INVALID_STATE;
    }
    if (status->stage == TECLA_LOCAL_MANAGEMENT_SAMPLE_RECEIVED) {
        xSemaphoreGive(s_monitor_mutex);
        return ESP_OK;
    }
    status->stage = stage == TECLA_WIRE_V3_MANAGEMENT_ACK_RECEIVED
        ? TECLA_LOCAL_MANAGEMENT_NODE_ACKNOWLEDGED
        : TECLA_LOCAL_MANAGEMENT_NODE_REJECTED;
    status->reason = reason;
    status->updated_monotonic_us = received_monotonic_us;
    xSemaphoreGive(s_monitor_mutex);
    return ESP_OK;
}

esp_err_t tecla_gateway_local_server_record_management_buffer_full(
    uint32_t firmware_node_id, const uint8_t boot_id[16], uint32_t wake_seq,
    uint64_t received_monotonic_us)
{
    if (firmware_node_id == 0U || boot_id == NULL || wake_seq == 0U ||
        wake_seq == UINT32_MAX) return ESP_ERR_INVALID_ARG;
    if (s_monitor_mutex == NULL ||
        xSemaphoreTake(s_monitor_mutex, pdMS_TO_TICKS(100)) != pdTRUE)
        return ESP_ERR_TIMEOUT;
    const int index = local_node_index(firmware_node_id);
    if (index < 0) {
        xSemaphoreGive(s_monitor_mutex);
        return ESP_ERR_NOT_FOUND;
    }
    tecla_gateway_local_management_t *status = &s_node_management[index];
    if (!status->valid || status->action != TECLA_WIRE_V3_SAMPLE_REQUEST ||
        status->wake_seq != wake_seq ||
        memcmp(status->boot_id, boot_id, sizeof(status->boot_id)) != 0) {
        xSemaphoreGive(s_monitor_mutex);
        return ESP_ERR_INVALID_STATE;
    }
    status->stage = TECLA_LOCAL_MANAGEMENT_SAMPLE_BUFFER_FULL;
    status->reason = TECLA_LOCAL_MANAGEMENT_REASON_RAW_BUFFER_FULL;
    status->updated_monotonic_us = received_monotonic_us;
    xSemaphoreGive(s_monitor_mutex);
    return ESP_OK;
}

uint8_t tecla_gateway_local_server_sample_decision_reason(
    uint32_t firmware_node_id, uint8_t effective_mode,
    uint8_t battery_percent,
    uint64_t now_monotonic_us)
{
    tecla_battery_cadence_config_t cadence_config = {0};
    if (tecla_gateway_local_server_get_battery_cadence_config(&cadence_config) != ESP_OK)
        tecla_battery_cadence_get_default_config(&cadence_config);
    if (firmware_node_id == 0U || s_monitor_mutex == NULL ||
        xSemaphoreTake(s_monitor_mutex, pdMS_TO_TICKS(100)) != pdTRUE)
        return TECLA_WIRE_V3_REASON_INVALID_NODE_MODE;
    if (effective_mode == 2U) {
        xSemaphoreGive(s_monitor_mutex);
        return TECLA_WIRE_V3_REASON_NODE_INACTIVE;
    }
    if (effective_mode != 1U && effective_mode != 3U) {
        xSemaphoreGive(s_monitor_mutex);
        return TECLA_WIRE_V3_REASON_INVALID_NODE_MODE;
    }
    const int index = local_node_index(firmware_node_id);
    if (index < 0) {
        xSemaphoreGive(s_monitor_mutex);
        return TECLA_WIRE_V3_REASON_INVALID_NODE_MODE;
    }
    if (s_manifest_node_valid[index]) {
        const char *state = s_manifest_nodes[index].administrative_state;
        if (strcmp(state, "INACTIVO") == 0 || strcmp(state, "RETIRADO") == 0) {
            xSemaphoreGive(s_monitor_mutex);
            return TECLA_WIRE_V3_REASON_NODE_INACTIVE;
        }
        if (strcmp(state, "EN MANTENIMIENTO") == 0 && effective_mode != 3U) {
            xSemaphoreGive(s_monitor_mutex);
            return TECLA_WIRE_V3_REASON_NODE_MAINTENANCE;
        }
// El nodo despierto aún puede reportar y recuperar su estado de comunicación.
        if (strcmp(state, "OPERATIVO") != 0 && strcmp(state, "ACTIVO") != 0 &&
            strcmp(state, "FALLANDO") != 0 &&
            !(effective_mode == 3U && strcmp(state, "EN MANTENIMIENTO") == 0)) {
            xSemaphoreGive(s_monitor_mutex);
            return TECLA_WIRE_V3_REASON_INVALID_NODE_MODE;
        }
    }
#if defined(CONFIG_TECLA_GATEWAY_TEST_FAST_CADENCE_30S) && CONFIG_TECLA_GATEWAY_TEST_FAST_CADENCE_30S
// La prueba rápida solo es local y omite la cadencia normal de lecturas.
    xSemaphoreGive(s_monitor_mutex);
    return TECLA_WIRE_V3_REASON_NONE;
#endif
    const tecla_gateway_local_node_report_t *report = &s_node_reports[index];
    (void)battery_percent;
    // Misma cadencia local que el gateway indica al nodo al responderle.
    uint32_t interval_seconds = local_cadence_seconds_locked((uint8_t)index, &cadence_config);
    if (interval_seconds == 0U) interval_seconds = 600U;
    // Tolerancia para que el despertar programado no quede "antes de tiempo"
    // por unos segundos de arranque o de reloj.
    const uint32_t slack_seconds = interval_seconds >= 60U ? 5U : 3U;
    interval_seconds -= slack_seconds;
// Los reportes viven en RAM; tras reiniciar, acepta una lectura para renovar la cadencia.
    const bool due = !report->valid || interval_seconds == 0U ||
        now_monotonic_us < report->received_monotonic_us ||
        now_monotonic_us - report->received_monotonic_us >=
            (uint64_t)interval_seconds * UINT64_C(1000000);
    xSemaphoreGive(s_monitor_mutex);
    return due ? TECLA_WIRE_V3_REASON_NONE : TECLA_WIRE_V3_REASON_SAMPLE_NOT_DUE;
}

esp_err_t tecla_gateway_local_server_record_battery_report(
    uint32_t firmware_node_id, const uint8_t boot_id[16], uint32_t sequence,
    uint16_t battery_millivolts, uint8_t battery_percent,
    uint64_t received_monotonic_us)
{
    const bool unavailable = battery_millivolts == UINT16_MAX &&
                              battery_percent == UINT8_MAX;
    const bool raw_only = battery_millivolts < UINT16_MAX &&
                          battery_percent == UINT8_MAX;
    const bool valid = battery_millivolts >= 2000U && battery_millivolts <= 6000U &&
                       battery_percent <= 100U;
    if (firmware_node_id == 0U || boot_id == NULL || sequence == 0U ||
        sequence == UINT32_MAX || (!unavailable && !raw_only && !valid))
        return ESP_ERR_INVALID_ARG;
    if (s_monitor_mutex == NULL ||
        xSemaphoreTake(s_monitor_mutex, pdMS_TO_TICKS(100)) != pdTRUE)
        return ESP_ERR_TIMEOUT;
    const int index = local_node_index(firmware_node_id);
    if (index < 0) {
        xSemaphoreGive(s_monitor_mutex);
        return ESP_ERR_NOT_FOUND;
    }
    tecla_gateway_local_battery_report_t *current = &s_node_battery_reports[index];
    if (current->valid && memcmp(current->boot_id, boot_id, 16U) == 0 &&
        sequence <= current->sequence) {
        xSemaphoreGive(s_monitor_mutex);
        return ESP_ERR_INVALID_STATE;
    }
    *current = (tecla_gateway_local_battery_report_t){
        .valid = true,
        .firmware_node_id = firmware_node_id,
        .sequence = sequence,
        .battery_millivolts = battery_millivolts,
        .battery_percent = battery_percent,
        .received_monotonic_us = received_monotonic_us,
    };
    memcpy(current->boot_id, boot_id, sizeof(current->boot_id));
    xSemaphoreGive(s_monitor_mutex);
    return ESP_OK;
}

static bool known_slot_measurement_pair(uint8_t slot_code, uint8_t measurement_code)
{
    return (slot_code == TECLA_WIRE_V3_SLOT_DHT22_1 &&
            (measurement_code == 1U || measurement_code == 2U)) ||
           (slot_code == TECLA_WIRE_V3_SLOT_VEML7700_1 && measurement_code == 7U) ||
           (slot_code >= TECLA_WIRE_V3_SLOT_SEN0193_A0 &&
            slot_code <= TECLA_WIRE_V3_SLOT_SEN0193_A3 &&
            measurement_code == TECLA_WIRE_V3_MEASUREMENT_SOIL_MOISTURE_PERCENT);
}

static bool known_local_reading_pair(uint8_t slot_code, uint8_t measurement_code)
{
    return known_slot_measurement_pair(slot_code, measurement_code) ||
        (slot_code >= TECLA_WIRE_V3_SLOT_SEN0193_A0 &&
         slot_code <= TECLA_WIRE_V3_SLOT_SEN0193_A3 &&
         measurement_code == TECLA_WIRE_V3_MEASUREMENT_DIAGNOSTIC_MILLIVOLTS);
}

static void average_filter_add(tecla_gateway_local_average_filter_t *filter,
                               uint8_t slot_code, uint8_t measurement_code)
{
    if (!known_slot_measurement_pair(slot_code, measurement_code) ||
        filter->pair_count >= TECLA_LOCAL_AVERAGE_MAX_PAIRS) return;
    for (uint8_t i = 0U; i < filter->pair_count; ++i)
        if (filter->slot_codes[i] == slot_code &&
            filter->measurement_codes[i] == measurement_code) return;
    filter->slot_codes[filter->pair_count] = slot_code;
    filter->measurement_codes[filter->pair_count] = measurement_code;
    filter->pair_count++;
}

esp_err_t tecla_gateway_local_server_prepare_average_filter(
    uint32_t firmware_node_id, tecla_gateway_local_average_filter_t *filter)
{
    if (firmware_node_id == 0U || filter == NULL) return ESP_ERR_INVALID_ARG;
    if (s_monitor_mutex == NULL ||
        xSemaphoreTake(s_monitor_mutex, pdMS_TO_TICKS(100)) != pdTRUE)
        return ESP_ERR_TIMEOUT;
    const int index = local_node_index(firmware_node_id);
    if (index < 0) {
        xSemaphoreGive(s_monitor_mutex);
        return ESP_ERR_NOT_FOUND;
    }
    memset(filter, 0, sizeof(*filter));
    filter->firmware_node_id = firmware_node_id;
    if (s_manifest_node_valid[index]) {
        const tecla_gateway_local_manifest_node_t *manifest = &s_manifest_nodes[index];
        for (uint8_t i = 0U; i < manifest->sensor_count; ++i) {
            const tecla_gateway_local_manifest_sensor_t *sensor = &manifest->sensors[i];
            if (sensor->wire_slot_code != 0U &&
                (strcmp(sensor->administrative_state, "OPERATIVO") == 0 ||
                 strcmp(sensor->administrative_state, "ACTIVO") == 0)) {
                if (sensor->wire_slot_code == 0x01U) {
                    average_filter_add(filter, 0x01U, 1U);
                    average_filter_add(filter, 0x01U, 2U);
                } else if (sensor->wire_slot_code == 0x02U) {
                    average_filter_add(filter, 0x02U, 7U);
                } else if (sensor->wire_slot_code >= TECLA_WIRE_V3_SLOT_SEN0193_A0 &&
                           sensor->wire_slot_code <= TECLA_WIRE_V3_SLOT_SEN0193_A3) {
                    average_filter_add(filter, sensor->wire_slot_code,
                        TECLA_WIRE_V3_MEASUREMENT_SOIL_MOISTURE_PERCENT);
                }
            }
        }
    } else if (s_node_capability_valid[index]) {
// Sin asignación del servidor, solo muestra las capacidades informadas por el nodo.
        for (uint8_t i = 0U; i < s_node_capability_counts[index]; ++i) {
            const tecla_gateway_local_capability_t *capability =
                &s_node_capabilities[index][i];
            for (uint8_t j = 0U; j < capability->measurement_count; ++j) {
                average_filter_add(filter, capability->slot_code,
                                   capability->measurement_codes[j]);
            }
        }
    }
    xSemaphoreGive(s_monitor_mutex);
    return ESP_OK;
}

esp_err_t tecla_gateway_local_server_update_node_ids(const uint32_t *firmware_node_ids,
                                                     uint8_t node_count)
{
    if ((node_count != 0U && firmware_node_ids == NULL) ||
        node_count > TECLA_LOCAL_SERVER_MAX_NODES) return ESP_ERR_INVALID_ARG;
    tecla_gateway_local_node_binding_t nodes[TECLA_LOCAL_SERVER_MAX_NODES] = {0};
    for (uint8_t i = 0U; i < node_count; ++i)
        nodes[i].firmware_node_id = firmware_node_ids[i];
    return tecla_gateway_local_server_update_node_registry(nodes, node_count,
        TECLA_LOCAL_REGISTRY_COMPILED_FALLBACK);
}

esp_err_t tecla_gateway_local_server_record_node_report(
    const tecla_gateway_local_node_report_t *report)
{
    if (report == NULL || report->firmware_node_id == 0U || report->sequence == 0U ||
        (report->protocol_version != 2U && report->protocol_version != TECLA_WIRE_V3_VERSION) ||
        report->reading_count > TECLA_LOCAL_SERVER_MAX_READINGS ||
        (report->battery_percent > 100U && report->battery_percent != UINT8_MAX) ||
        (report->protocol_version == TECLA_WIRE_V3_VERSION &&
         (report->effective_mode < 1U || report->effective_mode > 3U)))
        return ESP_ERR_INVALID_ARG;
    for (uint8_t i = 0U; i < report->reading_count; ++i) {
        const tecla_gateway_local_reading_t *reading = &report->readings[i];
        if (reading->slot_code == 0U || reading->slot_code == UINT8_MAX ||
            reading->measurement_code == 0U ||
            reading->measurement_code > TECLA_WIRE_V3_MAX_MEASUREMENTS ||
            reading->sensor_health == 0U || reading->sensor_health > 5U ||
            !known_local_reading_pair(reading->slot_code, reading->measurement_code) ||
            (reading->measurement_code ==
                TECLA_WIRE_V3_MEASUREMENT_DIAGNOSTIC_MILLIVOLTS &&
             (reading->value < 0.0f || reading->value >= 4096.0f)) ||
            (reading->measurement_code ==
                TECLA_WIRE_V3_MEASUREMENT_SOIL_MOISTURE_PERCENT &&
             ((reading->sensor_health == 1U &&
               (reading->value < 0.0f || reading->value > 100.0f)) ||
              (reading->sensor_health != 1U && reading->value != -1.0f))) ||
            !isfinite(reading->value)) return ESP_ERR_INVALID_ARG;
    }
    if (s_monitor_mutex == NULL ||
        xSemaphoreTake(s_monitor_mutex, pdMS_TO_TICKS(100)) != pdTRUE)
        return ESP_ERR_TIMEOUT;
    int node_index = -1;
    for (uint8_t i = 0U; i < s_node_count; ++i) {
        if (s_nodes[i].firmware_node_id == report->firmware_node_id) {
            node_index = (int)i;
            break;
        }
    }
    if (node_index < 0) {
        xSemaphoreGive(s_monitor_mutex);
        return ESP_ERR_NOT_FOUND;
    }
    const tecla_gateway_local_node_report_t *current = &s_node_reports[node_index];
    if (current->valid && current->protocol_version == report->protocol_version &&
        ((report->protocol_version == TECLA_WIRE_V3_VERSION &&
          memcmp(current->boot_id, report->boot_id, sizeof(report->boot_id)) == 0 &&
          report->sequence <= current->sequence) ||
         (report->protocol_version == 2U &&
          report->sequence == current->sequence))) {
        xSemaphoreGive(s_monitor_mutex);
        return ESP_ERR_INVALID_STATE;
    }
    s_node_reports[node_index] = *report;
    s_node_reports[node_index].valid = true;
    tecla_gateway_local_management_t *management = &s_node_management[node_index];
    if (report->protocol_version == TECLA_WIRE_V3_VERSION && management->valid &&
        management->action == TECLA_WIRE_V3_SAMPLE_REQUEST &&
        management->wake_seq == report->sequence &&
        memcmp(management->boot_id, report->boot_id, sizeof(management->boot_id)) == 0) {
        management->stage = TECLA_LOCAL_MANAGEMENT_SAMPLE_RECEIVED;
        management->reason = TECLA_WIRE_V3_REASON_NONE;
        management->updated_monotonic_us = report->received_monotonic_us;
    }
    xSemaphoreGive(s_monitor_mutex);
    return ESP_OK;
}

void tecla_gateway_local_server_clear_node_reports(void)
{
    if (s_monitor_mutex == NULL ||
        xSemaphoreTake(s_monitor_mutex, pdMS_TO_TICKS(100)) != pdTRUE) return;
    memset(s_node_reports, 0, sizeof(s_node_reports));
    memset(s_node_battery_reports, 0, sizeof(s_node_battery_reports));
    memset(s_node_capabilities, 0, sizeof(s_node_capabilities));
    memset(s_node_capability_counts, 0, sizeof(s_node_capability_counts));
    memset(s_node_capability_boot_ids, 0, sizeof(s_node_capability_boot_ids));
    memset(s_node_capability_sequences, 0, sizeof(s_node_capability_sequences));
    memset(s_node_capability_received_us, 0, sizeof(s_node_capability_received_us));
    memset(s_manifest_nodes, 0, sizeof(s_manifest_nodes));
    memset(s_manifest_node_valid, 0, sizeof(s_manifest_node_valid));
    memset(s_node_capability_valid, 0, sizeof(s_node_capability_valid));
    memset(s_node_management, 0, sizeof(s_node_management));
    xSemaphoreGive(s_monitor_mutex);
}
