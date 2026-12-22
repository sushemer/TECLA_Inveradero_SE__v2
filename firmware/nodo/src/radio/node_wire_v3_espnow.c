#include "node_wire_v3_espnow.h"
#include "../actuators/led_actuator.h"

#include <math.h>
#include <string.h>

#include "esp_event.h"
#include "esp_idf_version.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_now.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#include "modo_operacion.h"
#include "tecla_protocol.h"
#include "espnow_tx_gate.h"
#include "tecla_wire_v3.h"
#include "ciclo_nodo.h"
#include "channel_scan_policy.h"
#include "../configuracion/configuracion_sensores.h"
#include "../configuracion/command_config_state.h"
#include "../configuracion/manifest_config_state.h"
#include "../sensors/sensor_validation.h"
#include "../storage/command_config_nvs.h"
#include "../storage/configuracion_nvs.h"
#include "../storage/cadencia_gateway_nvs.h"
#include "../storage/manifest_config_nvs.h"
#include "../storage/node_radio_channel_nvs.h"
#include "../storage/node_identity.h"
#include "../storage/node_identity_nvs.h"
#include "esp_system.h"

#if __has_include("node_config.local.h")
#include "node_config.local.h"
#else
#include "node_config.example.h"
#endif

// menuconfig define el canal inicial; NVS conserva el último canal confirmado.
#if defined(CONFIG_TECLA_NODE_ESPNOW_INITIAL_CHANNEL)
#undef TECLA_ESPNOW_CHANNEL
#define TECLA_ESPNOW_CHANNEL CONFIG_TECLA_NODE_ESPNOW_INITIAL_CHANNEL
#endif

#define NODE_V3_RX_QUEUE_LENGTH 4U
#ifndef CONFIG_TECLA_NODE_RADIO_MAX_RETRIES
#define CONFIG_TECLA_NODE_RADIO_MAX_RETRIES 2
#endif
#ifndef CONFIG_TECLA_NODE_RADIO_RETRY_BACKOFF_MS
#define CONFIG_TECLA_NODE_RADIO_RETRY_BACKOFF_MS 250
#endif
#ifndef CONFIG_TECLA_NODE_MANAGEMENT_WINDOW_MS
#define CONFIG_TECLA_NODE_MANAGEMENT_WINDOW_MS 30000
#endif
#ifndef CONFIG_TECLA_NODE_MANAGEMENT_RETRY_MS
#define CONFIG_TECLA_NODE_MANAGEMENT_RETRY_MS 1500
#endif
#define NODE_V3_MAX_RETRIES CONFIG_TECLA_NODE_RADIO_MAX_RETRIES
#define NODE_V3_RETRY_BACKOFF_MS CONFIG_TECLA_NODE_RADIO_RETRY_BACKOFF_MS
#define NODE_V3_MANAGEMENT_WINDOW_MS CONFIG_TECLA_NODE_MANAGEMENT_WINDOW_MS
#define NODE_V3_MANAGEMENT_RETRY_MS CONFIG_TECLA_NODE_MANAGEMENT_RETRY_MS
#ifndef CONFIG_TECLA_NODE_ESPNOW_SCAN_FIRST_CHANNEL
#define CONFIG_TECLA_NODE_ESPNOW_SCAN_FIRST_CHANNEL 1U
#endif
#ifndef CONFIG_TECLA_NODE_ESPNOW_SCAN_LAST_CHANNEL
#define CONFIG_TECLA_NODE_ESPNOW_SCAN_LAST_CHANNEL 13U
#endif
#define NODE_V3_SCAN_FIRST_CHANNEL CONFIG_TECLA_NODE_ESPNOW_SCAN_FIRST_CHANNEL
#define NODE_V3_SCAN_LAST_CHANNEL CONFIG_TECLA_NODE_ESPNOW_SCAN_LAST_CHANNEL
#if defined(CONFIG_TECLA_NODE_ESPNOW_ENABLE) && \
    CONFIG_TECLA_NODE_ESPNOW_ENABLE && \
    NODE_V3_SCAN_FIRST_CHANNEL > NODE_V3_SCAN_LAST_CHANNEL
#error "El primer canal de busqueda debe ser menor o igual que el ultimo"
#endif
#define NODE_V3_TX_CALLBACK_TIMEOUT_MS 500U

typedef struct {
    uint8_t source_mac[ESP_NOW_ETH_ALEN];
    uint16_t frame_len;
    uint8_t frame[TECLA_WIRE_V3_MAX_FRAME_SIZE];
} node_v3_rx_item_t;

static const char *TAG = "node_wire_v3";
static uint32_t s_firmware_node_id;
static uint32_t s_management_seq;
static uint32_t s_command_ack_seq;
static uint8_t s_boot_id[16];
static uint8_t s_gateway_mac[ESP_NOW_ETH_ALEN];
static uint8_t s_current_channel;
static QueueHandle_t s_rx_queue;
static QueueHandle_t s_tx_status_queue;
static SemaphoreHandle_t s_tx_mutex;
static tecla_espnow_tx_gate_t s_tx_gate;
static bool s_radio_ready;
static bool s_manifest_applied;
static tecla_wire_v3_manifest_config_t s_manifest_config;
static tecla_node_command_state_t s_command_state;

static bool channel_is_valid(uint8_t channel)
{
    return channel >= 1U && channel <= 14U;
}

static void remember_current_channel(void)
{
    uint8_t channel = 0U;
    wifi_second_chan_t second_channel = WIFI_SECOND_CHAN_NONE;
    if (esp_wifi_get_channel(&channel, &second_channel) != ESP_OK ||
        !channel_is_valid(channel)) return;
    s_current_channel = channel;
    const esp_err_t save_err = tecla_node_radio_channel_nvs_save(channel);
    if (save_err != ESP_OK)
        ESP_LOGW(TAG, "Canal %u recibido del gateway, pero no se guardó en NVS (%s)",
            (unsigned)channel, esp_err_to_name(save_err));
}

static void record_send_callback(esp_now_send_status_t status)
{
    if (s_tx_status_queue != NULL)
        (void)xQueueSend(s_tx_status_queue, &status, 0U);
}

#if ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(5, 5, 0)
static void send_callback(const esp_now_send_info_t *tx_info,
                          esp_now_send_status_t status)
{
    (void)tx_info;
    record_send_callback(status);
}
#else
static void send_callback(const uint8_t *mac_addr,
                          esp_now_send_status_t status)
{
    (void)mac_addr;
    record_send_callback(status);
}
#endif

/* Serialize every local transmission until the ESP-NOW MAC callback reports
 * completion. A timeout deliberately leaves the gate busy: a late callback
 * must be consumed before another frame can be sent. Application ACKs remain
 * a separate end-to-end confirmation layer. */
static esp_err_t send_frame_and_wait(const uint8_t *destination_mac,
                                     const uint8_t *frame, size_t frame_len)
{
    if (destination_mac == NULL || frame == NULL || frame_len == 0U ||
        frame_len > TECLA_WIRE_V3_MAX_FRAME_SIZE || s_tx_mutex == NULL ||
        s_tx_status_queue == NULL) return ESP_ERR_INVALID_ARG;
    if (xSemaphoreTake(s_tx_mutex,
            pdMS_TO_TICKS(NODE_V3_TX_CALLBACK_TIMEOUT_MS * 2U)) != pdTRUE)
        return ESP_ERR_TIMEOUT;

    if (tecla_espnow_tx_gate_is_in_flight(&s_tx_gate)) {
        esp_now_send_status_t previous_status = ESP_NOW_SEND_FAIL;
        if (xQueueReceive(s_tx_status_queue, &previous_status,
                pdMS_TO_TICKS(NODE_V3_TX_CALLBACK_TIMEOUT_MS)) != pdTRUE) {
            xSemaphoreGive(s_tx_mutex);
            return ESP_ERR_TIMEOUT;
        }
        bool previous_succeeded = false;
        if (!tecla_espnow_tx_gate_complete(&s_tx_gate,
                previous_status == ESP_NOW_SEND_SUCCESS) ||
            !tecla_espnow_tx_gate_finish(&s_tx_gate, &previous_succeeded)) {
            xSemaphoreGive(s_tx_mutex);
            return ESP_ERR_INVALID_STATE;
        }
        ESP_LOGD(TAG, "Callback tardío previo (%s); continúa la trama actual",
                 previous_succeeded ? "MAC OK" : "MAC falló");
    } else {
        esp_now_send_status_t stale_status;
        while (xQueueReceive(s_tx_status_queue, &stale_status, 0U) == pdTRUE) {}
    }

    if (!tecla_espnow_tx_gate_begin(&s_tx_gate)) {
        xSemaphoreGive(s_tx_mutex);
        return ESP_ERR_INVALID_STATE;
    }
    const esp_err_t enqueue_err = esp_now_send(destination_mac, frame, frame_len);
    if (enqueue_err != ESP_OK) {
        (void)tecla_espnow_tx_gate_cancel(&s_tx_gate);
        xSemaphoreGive(s_tx_mutex);
        return enqueue_err;
    }

    esp_now_send_status_t status = ESP_NOW_SEND_FAIL;
    if (xQueueReceive(s_tx_status_queue, &status,
            pdMS_TO_TICKS(NODE_V3_TX_CALLBACK_TIMEOUT_MS)) != pdTRUE) {
        xSemaphoreGive(s_tx_mutex);
        return ESP_ERR_TIMEOUT;
    }
    bool succeeded = false;
    const bool completed = tecla_espnow_tx_gate_complete(&s_tx_gate,
        status == ESP_NOW_SEND_SUCCESS) &&
        tecla_espnow_tx_gate_finish(&s_tx_gate, &succeeded);
    xSemaphoreGive(s_tx_mutex);
    if (!completed) return ESP_ERR_INVALID_STATE;
    return succeeded ? ESP_OK : ESP_FAIL;
}

static void generate_boot_id(uint8_t out[16])
{
    esp_fill_random(out, 16U);
    out[6] = (uint8_t)((out[6] & 0x0FU) | 0x40U);
    out[8] = (uint8_t)((out[8] & 0x3FU) | 0x80U);
}

static bool mac_is_configured_unicast(const uint8_t mac[ESP_NOW_ETH_ALEN])
{
    uint8_t aggregate = 0U;
    for (size_t i = 0U; i < ESP_NOW_ETH_ALEN; ++i) aggregate |= mac[i];
    return aggregate != 0U && (mac[0] & 1U) == 0U;
}

#if defined(CONFIG_TECLA_NODE_GATEWAY_STA_MAC)
static int mac_hex_value(char character)
{
    if (character >= '0' && character <= '9') return character - '0';
    if (character >= 'a' && character <= 'f') return character - 'a' + 10;
    if (character >= 'A' && character <= 'F') return character - 'A' + 10;
    return -1;
}
#endif

static bool parse_gateway_mac(uint8_t mac_out[ESP_NOW_ETH_ALEN])
{
    if (mac_out == NULL) return false;
#if defined(CONFIG_TECLA_NODE_GATEWAY_STA_MAC)
    const char *text = CONFIG_TECLA_NODE_GATEWAY_STA_MAC;
    if (text == NULL || strlen(text) != 17U) return false;
    for (size_t i = 0U; i < ESP_NOW_ETH_ALEN; ++i) {
        const size_t offset = i * 3U;
        const int high = mac_hex_value(text[offset]);
        const int low = mac_hex_value(text[offset + 1U]);
        if (high < 0 || low < 0 ||
            (i < ESP_NOW_ETH_ALEN - 1U && text[offset + 2U] != ':'))
            return false;
        mac_out[i] = (uint8_t)((high << 4) | low);
    }
    return text[17] == '\0';
#else
    const uint8_t fallback[ESP_NOW_ETH_ALEN] = TECLA_GATEWAY_STA_MAC;
    memcpy(mac_out, fallback, sizeof(fallback));
    return true;
#endif
}

static void receive_callback(const esp_now_recv_info_t *info,
                             const uint8_t *data, int data_len)
{
    if (s_rx_queue == NULL || info == NULL || info->src_addr == NULL ||
        data == NULL || data_len <= 0 ||
        data_len > (int)TECLA_WIRE_V3_MAX_FRAME_SIZE) return;
    node_v3_rx_item_t item = {0};
    memcpy(item.source_mac, info->src_addr, ESP_NOW_ETH_ALEN);
    memcpy(item.frame, data, (size_t)data_len);
    item.frame_len = (uint16_t)data_len;
    (void)xQueueSend(s_rx_queue, &item, 0U);
}

/* Identidad por MAC: el gateway resolvió esta placa por su MAC y respondió con
 * el ID que la plataforma le asignó. Se guarda en NVS y se reinicia para que
 * todo el estado (manifiesto, cadencia, comandos) use ese ID desde el arranque. */
static void adoptar_id_del_gateway(uint32_t gateway_id, uint8_t frame_type)
{
#if defined(CONFIG_TECLA_NODE_ID_FROM_GATEWAY) && CONFIG_TECLA_NODE_ID_FROM_GATEWAY
    if (!tecla_node_identity_should_adopt(s_firmware_node_id, gateway_id, frame_type)) return;
    ESP_LOGW(TAG, "El gateway identifica esta placa por su MAC con el ID %lu (tenía %lu); se guarda y se reinicia",
             (unsigned long)gateway_id, (unsigned long)s_firmware_node_id);
    const esp_err_t err = tecla_node_identity_nvs_reprovision(gateway_id, true);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "No se pudo guardar el ID asignado por el gateway: %s", esp_err_to_name(err));
        return;
    }
    esp_restart();
#else
    (void)gateway_id;
    (void)frame_type;
#endif
}

static esp_err_t initialize_radio(uint32_t firmware_node_id)
{
    if (firmware_node_id == 0U) return ESP_ERR_INVALID_ARG;
    if (s_radio_ready) {
        return s_firmware_node_id == firmware_node_id ? ESP_OK : ESP_ERR_INVALID_STATE;
    }
    uint8_t configured_gateway_mac[ESP_NOW_ETH_ALEN] = {0};
    if (!parse_gateway_mac(configured_gateway_mac) ||
        !mac_is_configured_unicast(configured_gateway_mac) ||
        !channel_is_valid(TECLA_ESPNOW_CHANNEL) ||
        NODE_V3_SCAN_FIRST_CHANNEL < 1U || NODE_V3_SCAN_FIRST_CHANNEL > 14U ||
        NODE_V3_SCAN_LAST_CHANNEL < NODE_V3_SCAN_FIRST_CHANNEL ||
        NODE_V3_SCAN_LAST_CHANNEL > 14U) {
        ESP_LOGE(TAG, "Revise la MAC STA del gateway (AA:BB:CC:DD:EE:FF) y el rango de canales en menuconfig");
        return ESP_ERR_INVALID_ARG;
    }
    s_current_channel = TECLA_ESPNOW_CHANNEL;
    if (s_current_channel < NODE_V3_SCAN_FIRST_CHANNEL ||
        s_current_channel > NODE_V3_SCAN_LAST_CHANNEL)
        s_current_channel = NODE_V3_SCAN_FIRST_CHANNEL;
    uint8_t stored_channel = 0U;
    bool stored_channel_found = false;
    const esp_err_t channel_load_err = tecla_node_radio_channel_nvs_load(
        &stored_channel, &stored_channel_found);
    if (channel_load_err == ESP_OK && stored_channel_found &&
        stored_channel >= NODE_V3_SCAN_FIRST_CHANNEL &&
        stored_channel <= NODE_V3_SCAN_LAST_CHANNEL)
        s_current_channel = stored_channel;
    else if (channel_load_err == ESP_OK && stored_channel_found)
        ESP_LOGW(TAG, "Canal guardado %u está fuera del rango configurado %u-%u; se usará el primer canal permitido",
            (unsigned)stored_channel, (unsigned)NODE_V3_SCAN_FIRST_CHANNEL,
            (unsigned)NODE_V3_SCAN_LAST_CHANNEL);
    else if (channel_load_err != ESP_OK)
        ESP_LOGW(TAG, "No se pudo leer el canal guardado; se usará el primer canal configurado (%s)",
            esp_err_to_name(channel_load_err));
    memcpy(s_gateway_mac, configured_gateway_mac, sizeof(s_gateway_mac));
    s_rx_queue = xQueueCreate(NODE_V3_RX_QUEUE_LENGTH, sizeof(node_v3_rx_item_t));
    if (s_rx_queue == NULL) return ESP_ERR_NO_MEM;
    s_tx_status_queue = xQueueCreate(1U, sizeof(esp_now_send_status_t));
    s_tx_mutex = xSemaphoreCreateMutex();
    if (s_tx_status_queue == NULL || s_tx_mutex == NULL) return ESP_ERR_NO_MEM;
    tecla_espnow_tx_gate_init(&s_tx_gate);

    esp_err_t err = esp_netif_init();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) return err;
    err = esp_event_loop_create_default();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) return err;
    if (esp_netif_create_default_wifi_sta() == NULL) return ESP_ERR_NO_MEM;

    const wifi_init_config_t wifi_config = WIFI_INIT_CONFIG_DEFAULT();
    if ((err = esp_wifi_init(&wifi_config)) != ESP_OK) return err;
#if defined(CONFIG_TECLA_NODE_WIFI_COUNTRY_CODE)
// El país limita los canales que el nodo puede buscar y usar.
    if ((err = esp_wifi_set_country_code(
            CONFIG_TECLA_NODE_WIFI_COUNTRY_CODE, false)) != ESP_OK) return err;
#endif
    if ((err = esp_wifi_set_storage(WIFI_STORAGE_RAM)) != ESP_OK) return err;
    if ((err = esp_wifi_set_mode(WIFI_MODE_STA)) != ESP_OK) return err;
    if ((err = esp_wifi_start()) != ESP_OK) return err;
    err = esp_wifi_set_channel(s_current_channel, WIFI_SECOND_CHAN_NONE);
    if (err != ESP_OK && s_current_channel != NODE_V3_SCAN_FIRST_CHANNEL) {
        ESP_LOGW(TAG, "Canal guardado %u no está permitido (%s); se usará %u y se recorrerá el rango",
            (unsigned)s_current_channel, esp_err_to_name(err),
            (unsigned)NODE_V3_SCAN_FIRST_CHANNEL);
        s_current_channel = NODE_V3_SCAN_FIRST_CHANNEL;
        err = esp_wifi_set_channel(s_current_channel, WIFI_SECOND_CHAN_NONE);
    }
    if (err != ESP_OK) return err;
    if ((err = esp_now_init()) != ESP_OK) return err;
    if ((err = esp_now_register_send_cb(send_callback)) != ESP_OK) return err;

    esp_now_peer_info_t peer = {0};
    memcpy(peer.peer_addr, s_gateway_mac, ESP_NOW_ETH_ALEN);
// El canal 0 usa el canal actual de la radio.
    peer.channel = 0U;
    peer.ifidx = WIFI_IF_STA;
    peer.encrypt = false;
    if ((err = esp_now_add_peer(&peer)) != ESP_OK) return err;
    if ((err = esp_now_register_recv_cb(receive_callback)) != ESP_OK) return err;

    generate_boot_id(s_boot_id);
    s_firmware_node_id = firmware_node_id;
    s_radio_ready = true;
    ESP_LOGI(TAG, "Radio lista en canal %u; si no hay respuesta buscará canales %u-%u",
        (unsigned)s_current_channel, (unsigned)NODE_V3_SCAN_FIRST_CHANNEL,
        (unsigned)NODE_V3_SCAN_LAST_CHANNEL);
    ESP_LOGW(TAG, "ESP-NOW unicast activo sin CCMP (peer encrypt=false)");
    return ESP_OK;
}

esp_err_t tecla_node_wire_v3_radio_start(uint32_t firmware_node_id)
{
    return initialize_radio(firmware_node_id);
}

static uint8_t mode_to_wire(uint8_t mode)
{
    if (mode == TECLA_NODO_INACTIVO) return 2U;
    if (mode == TECLA_NODO_EN_MANTENIMIENTO) return 3U;
    return 1U;
}

static void fill_capabilities(tecla_wire_v3_capabilities_t *capabilities)
{
    if (capabilities == NULL) return;
    memset(capabilities, 0, sizeof(*capabilities));
#if TECLA_NODE_HAS_DHT22
    tecla_wire_v3_capability_t *dht =
        &capabilities->slots[capabilities->slot_count++];
    dht->slot_code = TECLA_WIRE_V3_SLOT_DHT22_1;
    dht->measurement_count = 2U;
    dht->measurement_codes[0] = 1U; // Temperatura
    dht->measurement_codes[1] = 2U; // Humedad relativa
#endif
#if TECLA_NODE_HAS_VEML7700
    tecla_wire_v3_capability_t *light =
        &capabilities->slots[capabilities->slot_count++];
    light->slot_code = TECLA_WIRE_V3_SLOT_VEML7700_1;
    light->measurement_count = 1U;
    light->measurement_codes[0] = 7U; // Iluminancia
#endif
#if TECLA_NODE_HAS_SEN0193
    const uint8_t sensor_slots[4] = {
        TECLA_WIRE_V3_SLOT_SEN0193_A0, TECLA_WIRE_V3_SLOT_SEN0193_A1,
        TECLA_WIRE_V3_SLOT_SEN0193_A2, TECLA_WIRE_V3_SLOT_SEN0193_A3,
    };
    for (size_t i = 0U; i < sizeof(sensor_slots) / sizeof(sensor_slots[0]); ++i) {
        tecla_wire_v3_capability_t *soil =
            &capabilities->slots[capabilities->slot_count++];
        soil->slot_code = sensor_slots[i];
        soil->measurement_count = 1U;
        soil->measurement_codes[0] = TECLA_WIRE_V3_MEASUREMENT_SOIL_MOISTURE_PERCENT;
    }
#endif
}

static esp_err_t send_capabilities(uint32_t wake_seq)
{
    tecla_wire_v3_header_t header = {
        .firmware_node_id = s_firmware_node_id,
        .seq = wake_seq,
        .type = TECLA_WIRE_V3_CAPABILITIES,
    };
    memcpy(header.boot_id, s_boot_id, sizeof(header.boot_id));
    tecla_wire_v3_message_t message = {0};
    fill_capabilities(&message.capabilities);
    uint8_t frame[TECLA_WIRE_V3_MAX_FRAME_SIZE];
    size_t frame_len = 0U;
    if (tecla_wire_v3_encode_typed(&header, &message, frame, sizeof(frame),
                                   &frame_len) != TECLA_WIRE_V3_OK)
        return ESP_ERR_INVALID_ARG;
    return send_frame_and_wait(s_gateway_mac, frame, frame_len);
}

static esp_err_t send_wake_heartbeat(
    const tecla_configuracion_nodo_t *configuration, uint32_t wake_seq,
    const tecla_battery_reading_t *battery,
    uint8_t frame[TECLA_WIRE_V3_MAX_FRAME_SIZE], size_t *frame_len)
{
    if (configuration == NULL || battery == NULL || frame == NULL || frame_len == NULL)
        return ESP_ERR_INVALID_ARG;
    tecla_wire_v3_header_t header = {
        .firmware_node_id = s_firmware_node_id,
        .seq = wake_seq,
        .type = TECLA_WIRE_V3_HEARTBEAT,
    };
    memcpy(header.boot_id, s_boot_id, sizeof(header.boot_id));
    tecla_wire_v3_message_t message = {0};
    message.heartbeat.command_config_revision_applied =
        s_command_state.applied_revision;
    message.heartbeat.battery_millivolts = battery->battery_millivolts;
    message.heartbeat.battery_percent = battery->percent_estimate;
#if defined(CONFIG_TECLA_NODE_LED_ACTUATOR) && CONFIG_TECLA_NODE_LED_ACTUATOR
    message.heartbeat.led_supported = true;
#endif
    message.heartbeat.effective_mode = mode_to_wire(configuration->estado_operativo);
    message.heartbeat.last_command_present = s_command_state.last_applied_present;
    if (s_command_state.last_applied_present) {
        memcpy(message.heartbeat.last_applied_command_id,
            s_command_state.last_applied.command_id, 16U);
    }
    if (s_manifest_applied) {
        memcpy(message.heartbeat.manifest_revision_applied,
            s_manifest_config.manifest_revision, 32U);
        memcpy(message.heartbeat.assignment_revision_applied,
            s_manifest_config.assignment_revision, 32U);
    }
    return tecla_wire_v3_encode_typed(&header, &message, frame,
        TECLA_WIRE_V3_MAX_FRAME_SIZE, frame_len) == TECLA_WIRE_V3_OK
        ? ESP_OK : ESP_ERR_INVALID_ARG;
}

static esp_err_t send_management_ack(uint32_t wake_seq,
    const tecla_wire_v3_management_response_t *response,
    uint8_t stage, uint8_t reason)
{
    tecla_wire_v3_header_t header = {
        .firmware_node_id = s_firmware_node_id,
        .seq = wake_seq,
        .type = TECLA_WIRE_V3_MANAGEMENT_ACK,
    };
    memcpy(header.boot_id, s_boot_id, sizeof(header.boot_id));
    tecla_wire_v3_message_t message = {0};
    message.management_ack.action = response->action;
    message.management_ack.stage = stage;
    message.management_ack.reason = reason;
    uint8_t frame[TECLA_WIRE_V3_MAX_FRAME_SIZE];
    size_t frame_len = 0U;
    if (tecla_wire_v3_encode_typed(&header, &message, frame, sizeof(frame),
                                   &frame_len) != TECLA_WIRE_V3_OK)
        return ESP_ERR_INVALID_ARG;
    return send_frame_and_wait(s_gateway_mac, frame, frame_len);
}

static esp_err_t send_manifest_ack(
    const tecla_wire_v3_header_t *received_header,
    const tecla_wire_v3_manifest_config_t *configuration,
    uint8_t stage, uint8_t reason)
{
    if (received_header == NULL || configuration == NULL) return ESP_ERR_INVALID_ARG;
    tecla_wire_v3_header_t header = *received_header;
    header.type = TECLA_WIRE_V3_MANIFEST_ACK;
    tecla_wire_v3_message_t message = {0};
    memcpy(message.manifest_ack.manifest_revision,
        configuration->manifest_revision, 32U);
    memcpy(message.manifest_ack.assignment_revision,
        configuration->assignment_revision, 32U);
    message.manifest_ack.stage = stage;
    message.manifest_ack.reason = reason;
    uint8_t frame[TECLA_WIRE_V3_MAX_FRAME_SIZE];
    size_t frame_len = 0U;
    if (tecla_wire_v3_encode_typed(&header, &message, frame, sizeof(frame),
            &frame_len) != TECLA_WIRE_V3_OK)
        return ESP_ERR_INVALID_ARG;
    return send_frame_and_wait(s_gateway_mac, frame, frame_len);
}

static esp_err_t send_command_ack(
    const tecla_wire_v3_command_config_t *command,
    uint32_t applied_revision, uint8_t stage, uint8_t reason)
{
    if (command == NULL || s_command_ack_seq >= UINT32_MAX - 1U)
        return ESP_ERR_INVALID_STATE;
    const uint32_t seq = ++s_command_ack_seq;
    tecla_wire_v3_header_t header = {
        .firmware_node_id = s_firmware_node_id,
        .seq = seq,
        .type = TECLA_WIRE_V3_COMMAND_ACK,
    };
    memcpy(header.boot_id, s_boot_id, sizeof(header.boot_id));
    tecla_wire_v3_message_t message = {0};
    memcpy(message.command_ack.command_id, command->command_id, 16U);
    message.command_ack.command_config_revision_expected =
        command->command_config_revision_expected;
    message.command_ack.command_config_revision_target =
        command->command_config_revision_target;
    message.command_ack.command_config_revision_applied = applied_revision;
    message.command_ack.stage = stage;
    message.command_ack.reason = reason;
    uint8_t frame[TECLA_WIRE_V3_MAX_FRAME_SIZE];
    size_t frame_len = 0U;
    if (tecla_wire_v3_encode_typed(&header, &message, frame, sizeof(frame),
            &frame_len) != TECLA_WIRE_V3_OK) return ESP_ERR_INVALID_ARG;
    return send_frame_and_wait(s_gateway_mac, frame, frame_len);
}

static esp_err_t send_command_terminal(
    const tecla_wire_v3_command_config_t *command,
    uint32_t applied_revision, uint8_t terminal_stage, uint8_t reason)
{
    /* The authenticated server accepts a correlated terminal ACK directly
     * after dispatch. Avoid back-to-back ESP-NOW sends for a command that is
     * already applied/rejected; the terminal result itself proves receipt. */
    return send_command_ack(command, applied_revision, terminal_stage, reason);
}

static void persist_command_rejection(
    const tecla_wire_v3_command_config_t *command, uint8_t reason)
{
    tecla_node_command_state_t next = s_command_state;
    if (!tecla_node_command_mark_rejected(&next, command, reason)) return;
    const esp_err_t saved = tecla_node_command_state_nvs_save(
        s_firmware_node_id, &next);
    if (saved == ESP_OK) s_command_state = next;
    else ESP_LOGE(TAG, "No se pudo guardar el rechazo de command_id (err=%s)",
                  esp_err_to_name(saved));
}

static esp_err_t process_command_config(
    const tecla_wire_v3_command_config_t *command,
    tecla_configuracion_nodo_t *runtime_configuration)
{
    if (command == NULL || runtime_configuration == NULL)
        return ESP_ERR_INVALID_ARG;
    tecla_wire_v3_capabilities_t capabilities = {0};
    fill_capabilities(&capabilities);
    uint8_t reason = TECLA_NODE_COMMAND_REASON_INVALID_STATE;
    const tecla_node_command_decision_t decision = tecla_node_command_decide(
        command, s_manifest_applied ? &s_manifest_config : NULL,
        &capabilities, &s_command_state, &reason);

    if (decision == TECLA_NODE_COMMAND_REJECT) {
        if (reason != TECLA_NODE_COMMAND_REASON_COMMAND_ID_CONFLICT)
            persist_command_rejection(command, reason);
        const esp_err_t ack_err = send_command_terminal(command,
            s_command_state.applied_revision, TECLA_WIRE_V3_COMMAND_ACK_REJECTED,
            reason);
        ESP_LOGW(TAG, "COMMAND_CONFIG rechazado; razón wire %u", (unsigned)reason);
        return ack_err;
    }
    if (decision == TECLA_NODE_COMMAND_ALREADY_APPLIED) {
        return send_command_terminal(command, s_command_state.applied_revision,
            TECLA_WIRE_V3_COMMAND_ACK_APPLIED, 0U);
    }
    if (decision == TECLA_NODE_COMMAND_ALREADY_REJECTED) {
        return send_command_terminal(command, s_command_state.applied_revision,
                                TECLA_WIRE_V3_COMMAND_ACK_REJECTED, reason);
    }
    if (decision == TECLA_NODE_COMMAND_NEW) {
        tecla_node_command_state_t pending = s_command_state;
        if (!tecla_node_command_set_pending(&pending, command)) {
            const uint8_t invalid_reason = TECLA_NODE_COMMAND_REASON_INVALID_STATE;
            persist_command_rejection(command, invalid_reason);
            return send_command_terminal(command, s_command_state.applied_revision,
                TECLA_WIRE_V3_COMMAND_ACK_REJECTED, invalid_reason);
        }
        const esp_err_t pending_err = tecla_node_command_state_nvs_save(
            s_firmware_node_id, &pending);
        if (pending_err != ESP_OK) {
            ESP_LOGE(TAG, "No se guardó COMMAND_CONFIG antes de ACK RECEIVED_NODE (%s)",
                     esp_err_to_name(pending_err));
            persist_command_rejection(command,
                TECLA_NODE_COMMAND_REASON_PERSISTENCE_FAILURE);
            return send_command_terminal(command, s_command_state.applied_revision,
                TECLA_WIRE_V3_COMMAND_ACK_REJECTED,
                TECLA_NODE_COMMAND_REASON_PERSISTENCE_FAILURE);
        }
        s_command_state = pending;
    }

// Reintenta una orden pendiente solo tras una autorización nueva del servidor.
    const esp_err_t received_err = send_command_ack(command, 0U,
        TECLA_WIRE_V3_COMMAND_ACK_RECEIVED_NODE, 0U);
    if (received_err != ESP_OK)
        ESP_LOGW(TAG, "No se pudo enviar RECEIVED_NODE (%s); se intentará al recibir otra entrega",
                 esp_err_to_name(received_err));

    tecla_configuracion_nodo_t next_runtime = *runtime_configuration;
    if (!tecla_node_command_apply_runtime(command, &s_manifest_config,
            &capabilities, &next_runtime)) {
        reason = TECLA_NODE_COMMAND_REASON_MANIFEST_MISMATCH;
        persist_command_rejection(command, reason);
        return send_command_ack(command, s_command_state.applied_revision,
                                TECLA_WIRE_V3_COMMAND_ACK_REJECTED, reason);
    }
    const esp_err_t config_err = tecla_configuracion_nvs_guardar(&next_runtime);
    if (config_err != ESP_OK) {
        reason = TECLA_NODE_COMMAND_REASON_PERSISTENCE_FAILURE;
        persist_command_rejection(command, reason);
        (void)send_command_ack(command, s_command_state.applied_revision,
                               TECLA_WIRE_V3_COMMAND_ACK_REJECTED,
                               reason);
        return config_err;
    }
    tecla_wire_v3_manifest_config_t next_manifest = s_manifest_config;
    next_manifest.sample_interval_s = command->sample_interval_s;
    const esp_err_t manifest_err = tecla_node_manifest_nvs_save(
        s_firmware_node_id, &next_manifest, &capabilities);
    if (manifest_err != ESP_OK) {
        ESP_LOGE(TAG, "No se pudo persistir la cadencia del comando junto al manifiesto (%s)",
                 esp_err_to_name(manifest_err));
        return manifest_err;
    }
    tecla_node_command_state_t applied = s_command_state;
    if (!tecla_node_command_mark_applied(&applied, command))
        return ESP_ERR_INVALID_STATE;
    const esp_err_t applied_err = tecla_node_command_state_nvs_save(
        s_firmware_node_id, &applied);
    if (applied_err != ESP_OK) {
// La copia PENDING permite reintentar la orden tras reiniciar.
        ESP_LOGE(TAG, "Configuración guardada, pero no se confirmó command_id en NVS (%s)",
                 esp_err_to_name(applied_err));
        return applied_err;
    }
    s_command_state = applied;
    s_manifest_config = next_manifest;
    *runtime_configuration = next_runtime;
    return send_command_ack(command, s_command_state.applied_revision,
                            TECLA_WIRE_V3_COMMAND_ACK_APPLIED, 0U);
}

static tecla_node_manifest_status_t aplicar_config_manifest(
    const tecla_wire_v3_manifest_config_t *incoming,
    tecla_configuracion_nodo_t *runtime_configuration)
{
    tecla_wire_v3_capabilities_t capabilities = {0};
    fill_capabilities(&capabilities);
    const tecla_node_manifest_status_t status =
        tecla_node_manifest_validate(incoming, &capabilities);
    if (status != TECLA_NODE_MANIFEST_OK) return status;
    tecla_configuracion_nodo_t next_runtime = *runtime_configuration;
    const tecla_node_manifest_status_t apply_status =
        tecla_node_manifest_apply_runtime(incoming, &capabilities, &next_runtime);
    if (apply_status != TECLA_NODE_MANIFEST_OK) return apply_status;
// Un manifiesto repetido no reescribe la memoria si la configuración no cambió.
    if (!s_manifest_applied ||
        !tecla_node_manifest_config_equal(&s_manifest_config, incoming)) {
        const esp_err_t saved = tecla_node_manifest_nvs_save(
            s_firmware_node_id, incoming, &capabilities);
        if (saved != ESP_OK) return TECLA_NODE_MANIFEST_INVALID_CONFIG;
    }
    *runtime_configuration = next_runtime;
    s_manifest_config = *incoming;
    s_manifest_applied = true;
    return TECLA_NODE_MANIFEST_OK;
}

esp_err_t tecla_node_wire_v3_radio_rendezvous(
    tecla_configuracion_nodo_t *configuration,
    const tecla_battery_reading_t *battery,
    bool *sample_requested,
    uint32_t *wake_seq_out,
    uint32_t *next_wake_interval_seconds_out)
{
    if (!s_radio_ready || configuration == NULL || battery == NULL ||
        sample_requested == NULL || wake_seq_out == NULL ||
        next_wake_interval_seconds_out == NULL) return ESP_ERR_INVALID_ARG;
    *sample_requested = false;
    *next_wake_interval_seconds_out = 0U;

    bool command_state_found = false;
    const esp_err_t command_state_err = tecla_node_command_state_nvs_load(
        s_firmware_node_id, &s_command_state, &command_state_found);
    if (command_state_err != ESP_OK) {
        ESP_LOGE(TAG, "Estado durable de comandos inválido; se bloquea el nodo (%s)",
                 esp_err_to_name(command_state_err));
        return command_state_err;
    }
    if (!command_state_found) tecla_node_command_state_clear(&s_command_state);

    tecla_wire_v3_capabilities_t compiled_capabilities = {0};
    fill_capabilities(&compiled_capabilities);
    bool stored_manifest_found = false;
    const esp_err_t manifest_load = tecla_node_manifest_nvs_load(
        s_firmware_node_id, &compiled_capabilities, &s_manifest_config,
        &stored_manifest_found);
    s_manifest_applied = manifest_load == ESP_OK && stored_manifest_found;
    if (s_manifest_applied) {
        const tecla_node_manifest_status_t apply_status =
            tecla_node_manifest_apply_runtime(&s_manifest_config,
                &compiled_capabilities, configuration);
        if (apply_status != TECLA_NODE_MANIFEST_OK) {
            ESP_LOGW(TAG, "Manifiesto local incompatible (%s); se solicitará uno nuevo",
                     tecla_node_manifest_status_name(apply_status));
            s_manifest_applied = false;
        }
    } else if (manifest_load != ESP_OK) {
        ESP_LOGW(TAG, "No se recuperó manifiesto local (%s); se solicita sincronización segura",
                 esp_err_to_name(manifest_load));
    }
    if (s_management_seq >= UINT32_MAX - 2U) {
// Renueva la sesión antes de que la secuencia llegue a su límite.
        generate_boot_id(s_boot_id);
        s_management_seq = 0U;
    }
    const uint32_t wake_seq = ++s_management_seq;
    *wake_seq_out = wake_seq;

    const esp_err_t capabilities_err = send_capabilities(wake_seq);
    if (capabilities_err != ESP_OK) {
        ESP_LOGW(TAG, "No se pudo anunciar capacidades compiladas (%s)",
                 esp_err_to_name(capabilities_err));
    }
    tecla_node_channel_scan_t channel_scan;
    if (!tecla_node_channel_scan_init(&channel_scan, s_current_channel,
            NODE_V3_SCAN_FIRST_CHANNEL, NODE_V3_SCAN_LAST_CHANNEL))
        return ESP_ERR_INVALID_ARG;
    const uint8_t scan_origin_channel = s_current_channel;
    uint8_t ignored_initial_channel = 0U;
    (void)tecla_node_channel_scan_next(&channel_scan, &ignored_initial_channel);
    uint8_t heartbeat_frame[TECLA_WIRE_V3_MAX_FRAME_SIZE];
    size_t heartbeat_len = 0U;
    esp_err_t err = ESP_OK;
    const int64_t deadline_us = esp_timer_get_time() +
        (int64_t)NODE_V3_MANAGEMENT_WINDOW_MS * 1000;
    int64_t next_retry_us = 0;
    bool heartbeat_sent = false;
    for (;;) {
        const int64_t now_us = esp_timer_get_time();
        if (now_us >= deadline_us) return ESP_ERR_TIMEOUT;
        if (!heartbeat_sent || now_us >= next_retry_us) {
            if (heartbeat_sent) {
                uint8_t candidate_channel = 0U;
                if (!tecla_node_channel_scan_next(&channel_scan,
                        &candidate_channel)) {
// Repite la búsqueda mientras siga abierta la ventana de gestión.
                    if (tecla_node_channel_scan_init(&channel_scan,
                            scan_origin_channel, NODE_V3_SCAN_FIRST_CHANNEL,
                            NODE_V3_SCAN_LAST_CHANNEL)) {
                        (void)tecla_node_channel_scan_next(&channel_scan,
                            &ignored_initial_channel);
                        (void)tecla_node_channel_scan_next(&channel_scan,
                            &candidate_channel);
                    }
                }
                if (channel_is_valid(candidate_channel) &&
                    candidate_channel != s_current_channel) {
                    (void)xQueueReset(s_rx_queue);
                    const esp_err_t channel_err = esp_wifi_set_channel(
                        candidate_channel, WIFI_SECOND_CHAN_NONE);
                    if (channel_err == ESP_OK) {
                        s_current_channel = candidate_channel;
                        ESP_LOGI(TAG, "Sin respuesta en el canal anterior; probando canal %u",
                            (unsigned)s_current_channel);
                        const esp_err_t capability_err = send_capabilities(wake_seq);
                        if (capability_err != ESP_OK)
                            ESP_LOGD(TAG, "CAPABILITIES no respondió en canal %u (%s)",
                                (unsigned)s_current_channel,
                                esp_err_to_name(capability_err));
                    } else {
                        ESP_LOGD(TAG, "Canal %u no permitido en esta región (%s); se continúa la búsqueda",
                            (unsigned)candidate_channel, esp_err_to_name(channel_err));
                    }
                }
            }
            err = send_wake_heartbeat(configuration, wake_seq, battery,
                                      heartbeat_frame, &heartbeat_len);
            if (err != ESP_OK) return err;
            err = send_frame_and_wait(s_gateway_mac, heartbeat_frame, heartbeat_len);
            if (err != ESP_OK) {
                ESP_LOGW(TAG, "No se pudo enviar el aviso de despertar (%s)",
                         esp_err_to_name(err));
            }
            heartbeat_sent = true;
            next_retry_us = now_us + (int64_t)NODE_V3_MANAGEMENT_RETRY_MS * 1000;
        }
        const int64_t wait_until_us = next_retry_us < deadline_us
            ? next_retry_us : deadline_us;
        const int64_t remaining_us = wait_until_us - esp_timer_get_time();
        const uint32_t wait_ms = remaining_us > 0
            ? (uint32_t)((remaining_us + 999) / 1000) : 1U;
        node_v3_rx_item_t item;
        if (xQueueReceive(s_rx_queue, &item, pdMS_TO_TICKS(wait_ms)) != pdTRUE)
            continue;
        if (memcmp(item.source_mac, s_gateway_mac, ESP_NOW_ETH_ALEN) != 0) continue;
        tecla_wire_v3_header_t incoming_header;
        tecla_wire_v3_message_t incoming_message;
        if (tecla_wire_v3_decode_typed(item.frame, item.frame_len,
                &incoming_header, &incoming_message) != TECLA_WIRE_V3_OK ||
            memcmp(incoming_header.boot_id, s_boot_id, sizeof(s_boot_id)) != 0)
            continue;
        if (incoming_header.firmware_node_id != s_firmware_node_id) {
            if (incoming_header.seq == wake_seq)
                adoptar_id_del_gateway(incoming_header.firmware_node_id, incoming_header.type);
            continue;
        }
        if (incoming_header.type == TECLA_WIRE_V3_COMMAND_CONFIG) {
            if (incoming_header.seq != wake_seq || incoming_header.seq == 0U ||
                incoming_header.seq == UINT32_MAX)
                continue;
            remember_current_channel();
            const esp_err_t command_err = process_command_config(
                &incoming_message.command_config, configuration);
            if (command_err != ESP_OK)
                ESP_LOGW(TAG, "Procesamiento de COMMAND_CONFIG terminó con %s",
                         esp_err_to_name(command_err));
            continue;
        }
        if (incoming_header.seq != wake_seq) continue;
// Guarda solo respuestas de este despertar; ignora tramas antiguas.
        remember_current_channel();
        if (incoming_header.type == TECLA_WIRE_V3_MANIFEST_CONFIG) {
            const tecla_node_manifest_status_t apply_status = aplicar_config_manifest(
                &incoming_message.manifest_config, configuration);
            const uint8_t stage = apply_status == TECLA_NODE_MANIFEST_OK ? 1U : 2U;
            const uint8_t reason = apply_status == TECLA_NODE_MANIFEST_OK ? 0U : 1U;
            const esp_err_t ack_err = send_manifest_ack(&incoming_header,
                &incoming_message.manifest_config, stage, reason);
            ESP_LOGI(TAG, "MANIFEST_CONFIG %s (%s), seq %lu; la siguiente trama anunciará los hashes aplicados",
                apply_status == TECLA_NODE_MANIFEST_OK ? "aplicado" : "rechazado",
                tecla_node_manifest_status_name(apply_status), (unsigned long)wake_seq);
            if (ack_err != ESP_OK)
                ESP_LOGW(TAG, "No se pudo enviar MANIFEST_ACK (%s); se reintentará al repetir heartbeat",
                         esp_err_to_name(ack_err));
            continue;
        }
        tecla_wire_v3_management_response_t response = {0};
        if (incoming_header.type != TECLA_WIRE_V3_MANAGEMENT_RESPONSE)
            continue;
        response = incoming_message.management_response;
#if defined(CONFIG_TECLA_NODE_LED_ACTUATOR) && CONFIG_TECLA_NODE_LED_ACTUATOR
        tecla_led_set_policy(response.led_policy_present && configuration->estado_operativo == TECLA_NODO_OPERATIVO ? &response.led_policy : NULL);
#endif
        *next_wake_interval_seconds_out = response.next_wake_interval_s;

        const bool node_can_sample = s_manifest_applied &&
            (configuration->estado_operativo == TECLA_NODO_OPERATIVO ||
             configuration->estado_operativo == TECLA_NODO_EN_MANTENIMIENTO) &&
            configuration->mascara_sensores_habilitados != 0U;
        const bool accepted = response.action == TECLA_WIRE_V3_SAMPLE_SKIP || node_can_sample;
        const uint8_t ack_stage = accepted
            ? TECLA_WIRE_V3_MANAGEMENT_ACK_RECEIVED
            : TECLA_WIRE_V3_MANAGEMENT_ACK_REJECTED;
        uint8_t reason = TECLA_WIRE_V3_REASON_NONE;
        if (!accepted) {
            if (configuration->estado_operativo == TECLA_NODO_INACTIVO)
                reason = TECLA_WIRE_V3_REASON_NODE_INACTIVE;
            else if (configuration->estado_operativo == TECLA_NODO_EN_MANTENIMIENTO)
                reason = TECLA_WIRE_V3_REASON_NODE_MAINTENANCE;
            else if (configuration->mascara_sensores_habilitados == 0U)
                reason = TECLA_WIRE_V3_REASON_NO_ENABLED_SENSORS;
            else
                reason = TECLA_WIRE_V3_REASON_INVALID_NODE_MODE;
        }
        const esp_err_t ack_err = send_management_ack(wake_seq, &response,
                                                       ack_stage, reason);
        if (ack_err != ESP_OK) {
            ESP_LOGW(TAG, "No se pudo enviar ACK de la instrucción (%s)",
                     esp_err_to_name(ack_err));
            return ack_err;
        }
        if (!accepted) return ESP_ERR_INVALID_STATE;
        *sample_requested = response.action == TECLA_WIRE_V3_SAMPLE_REQUEST;
        ESP_LOGI(TAG, "Rendezvous correlacionado boot/seq=%lu: %s (razón %u)",
                 (unsigned long)wake_seq,
                 *sample_requested ? "gateway solicita medir" : "gateway indica no medir",
                 (unsigned)response.reason);
        return ESP_OK;
    }
}

uint32_t tecla_node_wire_v3_radio_management_poll_interval_s(
    uint32_t fallback_seconds)
{
    if (s_manifest_applied &&
        s_manifest_config.management_poll_interval_s >= 60U &&
        s_manifest_config.management_poll_interval_s <= 86400U) {
        return s_manifest_config.management_poll_interval_s;
    }
    return fallback_seconds >= 60U && fallback_seconds <= 86400U
        ? fallback_seconds : TECLA_NODE_GATEWAY_WAKE_INITIAL_SECONDS;
}

static bool map_reading(uint8_t local_sensor_id, uint8_t local_measurement,
                        uint8_t *slot_code, uint8_t *measurement_code)
{
    if (local_sensor_id == TECLA_ID_SENSOR_DHT22 &&
        local_measurement == TECLA_TIPO_VALOR_TEMPERATURA) {
        *slot_code = TECLA_WIRE_V3_SLOT_DHT22_1; *measurement_code = 1U; return true;
    }
    if (local_sensor_id == TECLA_ID_SENSOR_DHT22 &&
        local_measurement == TECLA_TIPO_VALOR_HUMEDAD) {
        *slot_code = TECLA_WIRE_V3_SLOT_DHT22_1; *measurement_code = 2U; return true;
    }
    if (local_sensor_id == TECLA_ID_SENSOR_LUZ &&
        local_measurement == TECLA_TIPO_VALOR_LUZ) {
        *slot_code = TECLA_WIRE_V3_SLOT_VEML7700_1; *measurement_code = 7U; return true;
    }
    if (local_measurement == TECLA_TIPO_VALOR_HUMEDAD_SUELO &&
        local_sensor_id >= TECLA_ID_SENSOR_SEN0193_1 &&
        local_sensor_id <= TECLA_ID_SENSOR_SEN0193_4) {
        *slot_code = (uint8_t)(TECLA_WIRE_V3_SLOT_SEN0193_A0 +
            (local_sensor_id - TECLA_ID_SENSOR_SEN0193_1));
        *measurement_code = TECLA_WIRE_V3_MEASUREMENT_SOIL_MOISTURE_PERCENT;
        return true;
    }
    if (local_measurement == TECLA_TIPO_VALOR_DIAGNOSTICO_MILLIVOLTS &&
        local_sensor_id >= TECLA_ID_SENSOR_SEN0193_1 &&
        local_sensor_id <= TECLA_ID_SENSOR_SEN0193_4) {
        *slot_code = (uint8_t)(TECLA_WIRE_V3_SLOT_SEN0193_A0 +
            (local_sensor_id - TECLA_ID_SENSOR_SEN0193_1));
        *measurement_code = TECLA_WIRE_V3_MEASUREMENT_DIAGNOSTIC_MILLIVOLTS;
        return true;
    }
    return false;
}

static esp_err_t encode_sample(const tecla_configuracion_nodo_t *configuration,
                               const tecla_resultado_sensores_t *sample,
                               const tecla_battery_reading_t *battery,
                               uint8_t *frame, size_t frame_capacity,
                               size_t *frame_len, uint32_t seq)
{
    if (configuration == NULL || sample == NULL || battery == NULL ||
        frame == NULL || frame_len == NULL ||
        sample->cantidad > TECLA_MAX_LECTURAS) {
        return ESP_ERR_INVALID_ARG;
    }
    if ((configuration->estado_operativo != TECLA_NODO_OPERATIVO &&
         configuration->estado_operativo != TECLA_NODO_EN_MANTENIMIENTO) ||
        configuration->mascara_sensores_habilitados == 0U) {
        return ESP_ERR_INVALID_STATE;
    }
    tecla_wire_v3_header_t header = {
        .firmware_node_id = s_firmware_node_id,
        .seq = seq,
        .type = TECLA_WIRE_V3_TELEMETRY,
    };
    memcpy(header.boot_id, s_boot_id, sizeof(header.boot_id));

    tecla_wire_v3_message_t message = {0};
    tecla_wire_v3_telemetry_t *telemetry = &message.telemetry;
    telemetry->command_config_revision_applied = s_command_state.applied_revision;
    telemetry->effective_mode = mode_to_wire(configuration->estado_operativo);
    telemetry->sample_interval_s = configuration->intervalo_lectura_s;
    telemetry->sample_uptime_ms = (uint64_t)esp_timer_get_time() / 1000U;
    telemetry->time_quality = 0U;
    telemetry->battery_percent = battery->percent_estimate;
    if (!s_manifest_applied) return ESP_ERR_INVALID_STATE;
    memcpy(telemetry->manifest_revision, s_manifest_config.manifest_revision, 32U);
    memcpy(telemetry->assignment_revision,
        s_manifest_config.assignment_revision, 32U);
    bool degraded = false;
    for (size_t i = 0U; i < sample->cantidad; ++i) {
        const tecla_lectura_t *reading = &sample->lecturas[i];
        uint8_t slot_code = 0U;
        uint8_t measurement_code = 0U;
        if (!map_reading(reading->id_sensor, reading->tipo_valor,
                         &slot_code, &measurement_code) || !isfinite(reading->valor) ||
            reading->estado < TECLA_ESTADO_SENSOR_FUNCIONANDO ||
            reading->estado > TECLA_ESTADO_SENSOR_ERROR) {
            degraded = true;
            continue;
        }
        if (reading->estado != TECLA_ESTADO_SENSOR_FUNCIONANDO) degraded = true;
        tecla_wire_v3_reading_t *out =
            &telemetry->readings[telemetry->reading_count++];
        out->slot_code = slot_code;
        out->measurement_code = measurement_code;
        out->sensor_health = reading->estado;
        out->value = reading->valor;
    }
    telemetry->node_health = telemetry->reading_count == 0U ? 5U
        : (degraded ? 2U : 1U);
    return tecla_wire_v3_encode_typed(&header, &message, frame,
        frame_capacity, frame_len) == TECLA_WIRE_V3_OK ? ESP_OK : ESP_ERR_INVALID_ARG;
}

static bool wait_for_application_ack(uint32_t seq, uint8_t boot_id[16])
{
    const int64_t deadline_us = esp_timer_get_time() +
        (int64_t)TECLA_ACK_TIMEOUT_MS * 1000;
    while (true) {
        const int64_t remaining_us = deadline_us - esp_timer_get_time();
        if (remaining_us <= 0) return false;
        const uint32_t remaining_ms = (uint32_t)((remaining_us + 999) / 1000);
        node_v3_rx_item_t item;
        if (xQueueReceive(s_rx_queue, &item,
                          pdMS_TO_TICKS(remaining_ms)) != pdTRUE) return false;
        if (memcmp(item.source_mac, s_gateway_mac, ESP_NOW_ETH_ALEN) != 0) continue;
        tecla_wire_v3_header_t header;
        tecla_wire_v3_message_t message;
        if (tecla_wire_v3_decode_typed(item.frame, item.frame_len,
                &header, &message) != TECLA_WIRE_V3_OK ||
            header.type != TECLA_WIRE_V3_TELEMETRY_ACK ||
            header.firmware_node_id != s_firmware_node_id || header.seq != seq ||
            memcmp(header.boot_id, boot_id, sizeof(header.boot_id)) != 0) continue;
        if (message.telemetry_ack.scope == 1U ||
            message.telemetry_ack.scope == 2U) return true;
        if (message.telemetry_ack.scope == 3U) return false;
    }
}

esp_err_t tecla_node_wire_v3_radio_send_sample(
    const tecla_configuracion_nodo_t *configuration,
    const tecla_resultado_sensores_t *sample,
    uint32_t wake_seq,
    const tecla_battery_reading_t *battery)
{
    if (!s_radio_ready || !s_manifest_applied || wake_seq == 0U || wake_seq == UINT32_MAX)
        return ESP_ERR_INVALID_STATE;
    const uint32_t seq = wake_seq;
    uint8_t frame[TECLA_WIRE_V3_MAX_FRAME_SIZE];
    size_t frame_len = 0U;
    esp_err_t err = encode_sample(configuration, sample, battery, frame, sizeof(frame),
                                  &frame_len, seq);
    if (err != ESP_OK) return err;

    tecla_ciclo_contexto_t cycle;
    const tecla_ciclo_modo_t cycle_mode =
        configuration->estado_operativo == TECLA_NODO_EN_MANTENIMIENTO
            ? TECLA_CICLO_MODO_MANTENIMIENTO : TECLA_CICLO_MODO_OPERATIVO;
    if (!tecla_ciclo_iniciar(&cycle, cycle_mode))
        return ESP_ERR_INVALID_STATE;
    tecla_ciclo_entrada_t input = {.evento = TECLA_CICLO_EVENT_WAKE};
    tecla_ciclo_salida_t output = tecla_ciclo_procesar(&cycle, &input,
                                                        NODE_V3_MAX_RETRIES);
    if (output.accion != TECLA_CICLO_ACCION_OPEN_MANAGEMENT)
        return ESP_ERR_INVALID_STATE;
    input = (tecla_ciclo_entrada_t){.evento = TECLA_CICLO_EVENT_MANAGEMENT_DONE,
                                    .muestreo_debido = true};
    output = tecla_ciclo_procesar(&cycle, &input, NODE_V3_MAX_RETRIES);
    if (output.accion != TECLA_CICLO_ACCION_READ_SENSORS)
        return ESP_ERR_INVALID_STATE;
    input = (tecla_ciclo_entrada_t){.evento = TECLA_CICLO_EVENT_SAMPLE_READY,
        .boot_id = s_boot_id, .seq = seq, .frame_bytes = frame,
        .frame_len = frame_len};
    output = tecla_ciclo_procesar(&cycle, &input, NODE_V3_MAX_RETRIES);
    if (output.accion != TECLA_CICLO_ACCION_SEND_FRAME)
        return ESP_ERR_INVALID_STATE;

    bool acknowledged = false;
    while (!acknowledged) {
        const uint16_t attempt = output.intento_radio_siguiente;
        err = send_frame_and_wait(s_gateway_mac, cycle.frame_bytes, cycle.frame_len);
        if (err != ESP_OK) {
            input = (tecla_ciclo_entrada_t){
                .evento = TECLA_CICLO_EVENT_TX_CALLBACK_FAILED,
                .intento_radio = attempt,
            };
            output = tecla_ciclo_procesar(&cycle, &input, NODE_V3_MAX_RETRIES);
        } else if (wait_for_application_ack(seq, s_boot_id)) {
            input = (tecla_ciclo_entrada_t){.evento = TECLA_CICLO_EVENT_APP_ACK,
                .boot_id = s_boot_id, .seq = seq};
            output = tecla_ciclo_procesar(&cycle, &input, NODE_V3_MAX_RETRIES);
            acknowledged = output.estado == TECLA_CICLO_SLEEP_DECISION;
        } else {
            input = (tecla_ciclo_entrada_t){.evento = TECLA_CICLO_EVENT_ACK_TIMEOUT,
                .intento_radio = attempt};
            output = tecla_ciclo_procesar(&cycle, &input, NODE_V3_MAX_RETRIES);
        }
        if (acknowledged) break;
        if (output.accion == TECLA_CICLO_ACCION_WAIT_RETRY_BACKOFF) {
            const uint32_t backoff_ms = NODE_V3_RETRY_BACKOFF_MS <<
                (output.reintentos_usados > 2U ? 2U : output.reintentos_usados);
            vTaskDelay(pdMS_TO_TICKS(backoff_ms));
            input = (tecla_ciclo_entrada_t){
                .evento = TECLA_CICLO_EVENT_RETRY_DELAY_DONE,
                .intento_radio = output.intento_radio_siguiente,
            };
            output = tecla_ciclo_procesar(&cycle, &input, NODE_V3_MAX_RETRIES);
            if (output.accion != TECLA_CICLO_ACCION_SEND_FRAME)
                return ESP_FAIL;
        } else if (output.estado == TECLA_CICLO_SLEEP_DECISION) {
            return ESP_ERR_TIMEOUT;
        } else {
            return ESP_FAIL;
        }
    }
    ESP_LOGI(TAG, "ACK de aplicación correlacionado fw_node=%lu seq=%lu; gateway solo confirmó buffer local volatile",
             (unsigned long)s_firmware_node_id,
             (unsigned long)seq);
    return ESP_OK;
}
