#include "node_wire_v3_espnow.h"

#include <math.h>
#include <string.h>

#include "esp_event.h"
#include "esp_log.h"
#include "esp_now.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

#include "modo_operacion.h"
#include "tecla_protocol.h"
#include "tecla_wire_v3.h"
#include "ciclo_nodo.h"
#include "../configuracion/configuracion_sensores.h"
#include "../configuracion/manifest_config_state.h"
#include "../storage/manifest_config_nvs.h"

#if __has_include("node_config.local.h")
#include "node_config.local.h"
#else
#include "node_config.example.h"
#endif

#define NODE_V3_RX_QUEUE_LENGTH 4U
#define NODE_V3_MAX_RETRIES 2U
#define NODE_V3_RETRY_BACKOFF_MS 250U
#define NODE_V3_MANAGEMENT_WINDOW_MS 5000U
#define NODE_V3_MANAGEMENT_RETRY_MS 1500U

typedef struct {
    uint8_t source_mac[ESP_NOW_ETH_ALEN];
    uint16_t frame_len;
    uint8_t frame[TECLA_WIRE_V3_MAX_FRAME_SIZE];
} node_v3_rx_item_t;

static const char *TAG = "node_wire_v3";
static uint32_t s_firmware_node_id;
static uint32_t s_management_seq;
static uint8_t s_boot_id[16];
static uint8_t s_gateway_mac[ESP_NOW_ETH_ALEN];
static QueueHandle_t s_rx_queue;
static bool s_radio_ready;
static bool s_manifest_applied;
static tecla_wire_v3_manifest_config_t s_manifest_config;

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

static esp_err_t initialize_radio(uint32_t firmware_node_id)
{
    if (firmware_node_id == 0U) return ESP_ERR_INVALID_ARG;
    if (s_radio_ready) {
        return s_firmware_node_id == firmware_node_id ? ESP_OK : ESP_ERR_INVALID_STATE;
    }
    const uint8_t configured_gateway_mac[ESP_NOW_ETH_ALEN] = TECLA_GATEWAY_STA_MAC;
    if (!mac_is_configured_unicast(configured_gateway_mac) ||
        TECLA_ESPNOW_CHANNEL < 1U || TECLA_ESPNOW_CHANNEL > 14U) {
        ESP_LOGE(TAG, "Radio v3 requiere MAC unicast local del gateway y canal valido");
        return ESP_ERR_INVALID_ARG;
    }
    memcpy(s_gateway_mac, configured_gateway_mac, sizeof(s_gateway_mac));
    s_rx_queue = xQueueCreate(NODE_V3_RX_QUEUE_LENGTH, sizeof(node_v3_rx_item_t));
    if (s_rx_queue == NULL) return ESP_ERR_NO_MEM;

    esp_err_t err = esp_netif_init();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) return err;
    err = esp_event_loop_create_default();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) return err;
    if (esp_netif_create_default_wifi_sta() == NULL) return ESP_ERR_NO_MEM;

    const wifi_init_config_t wifi_config = WIFI_INIT_CONFIG_DEFAULT();
    if ((err = esp_wifi_init(&wifi_config)) != ESP_OK) return err;
    if ((err = esp_wifi_set_storage(WIFI_STORAGE_RAM)) != ESP_OK) return err;
    if ((err = esp_wifi_set_mode(WIFI_MODE_STA)) != ESP_OK) return err;
    if ((err = esp_wifi_start()) != ESP_OK) return err;
    if ((err = esp_wifi_set_channel(TECLA_ESPNOW_CHANNEL,
                                    WIFI_SECOND_CHAN_NONE)) != ESP_OK) return err;
    if ((err = esp_now_init()) != ESP_OK) return err;

    esp_now_peer_info_t peer = {0};
    memcpy(peer.peer_addr, s_gateway_mac, ESP_NOW_ETH_ALEN);
    peer.channel = TECLA_ESPNOW_CHANNEL;
    peer.ifidx = WIFI_IF_STA;
    peer.encrypt = false;
    if ((err = esp_now_add_peer(&peer)) != ESP_OK) return err;
    if ((err = esp_now_register_recv_cb(receive_callback)) != ESP_OK) return err;

    generate_boot_id(s_boot_id);
    s_firmware_node_id = firmware_node_id;
    s_radio_ready = true;
    ESP_LOGW(TAG, "ESP-NOW v3 unicast activo sin CCMP (peer encrypt=false)");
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
#if TECLA_PROFILE_HAS_DHT22
    tecla_wire_v3_capability_t *dht =
        &capabilities->slots[capabilities->slot_count++];
    dht->slot_code = 0x01U;
    dht->measurement_count = 2U;
    dht->measurement_codes[0] = 1U; /* Temperatura */
    dht->measurement_codes[1] = 2U; /* Humedad relativa */
#endif
#if TECLA_PROFILE_HAS_VEML7700
    tecla_wire_v3_capability_t *light =
        &capabilities->slots[capabilities->slot_count++];
    light->slot_code = 0x02U;
    light->measurement_count = 1U;
    light->measurement_codes[0] = 7U; /* Iluminancia */
#endif
    /* SEN0193 is intentionally not announced until ADS1115, scale and
     * calibration are active in this firmware profile. */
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
    return esp_now_send(s_gateway_mac, frame, frame_len);
}

static esp_err_t send_wake_heartbeat(
    const tecla_configuracion_nodo_t *configuration, uint32_t wake_seq,
    uint8_t frame[TECLA_WIRE_V3_MAX_FRAME_SIZE], size_t *frame_len)
{
    if (configuration == NULL || frame == NULL || frame_len == NULL)
        return ESP_ERR_INVALID_ARG;
    tecla_wire_v3_header_t header = {
        .firmware_node_id = s_firmware_node_id,
        .seq = wake_seq,
        .type = TECLA_WIRE_V3_HEARTBEAT,
    };
    memcpy(header.boot_id, s_boot_id, sizeof(header.boot_id));
    tecla_wire_v3_message_t message = {0};
    message.heartbeat.command_config_revision_applied = 0U;
    message.heartbeat.effective_mode = mode_to_wire(configuration->estado_operativo);
    message.heartbeat.last_command_present = false;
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
    return esp_now_send(s_gateway_mac, frame, frame_len);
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
    return esp_now_send(s_gateway_mac, frame, frame_len);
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
    /* The gateway may repeat MANIFEST_CONFIG after a lost radio ACK. Do not
     * rewrite flash when the already validated snapshot is semantically equal. */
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
    bool *sample_requested,
    uint32_t *wake_seq_out)
{
    if (!s_radio_ready || configuration == NULL || sample_requested == NULL ||
        wake_seq_out == NULL) return ESP_ERR_INVALID_ARG;
    *sample_requested = false;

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
        /* Rotate the radio session before sequence wrap; do not reuse a seq in
         * the same boot namespace. */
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
            err = send_wake_heartbeat(configuration, wake_seq,
                                      heartbeat_frame, &heartbeat_len);
            if (err != ESP_OK) return err;
            err = esp_now_send(s_gateway_mac, heartbeat_frame, heartbeat_len);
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
            incoming_header.firmware_node_id != s_firmware_node_id ||
            incoming_header.seq != wake_seq ||
            memcmp(incoming_header.boot_id, s_boot_id, sizeof(s_boot_id)) != 0)
            continue;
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

        const bool node_can_sample = s_manifest_applied &&
            configuration->estado_operativo == TECLA_NODO_OPERATIVO &&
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

static bool map_reading(uint8_t local_sensor_id, uint8_t local_measurement,
                        uint8_t *slot_code, uint8_t *measurement_code)
{
    if (local_sensor_id == TECLA_ID_SENSOR_DHT22 &&
        local_measurement == TECLA_TIPO_VALOR_TEMPERATURA) {
        *slot_code = 0x01U; *measurement_code = 1U; return true;
    }
    if (local_sensor_id == TECLA_ID_SENSOR_DHT22 &&
        local_measurement == TECLA_TIPO_VALOR_HUMEDAD) {
        *slot_code = 0x01U; *measurement_code = 2U; return true;
    }
    if (local_sensor_id == TECLA_ID_SENSOR_LUZ &&
        local_measurement == TECLA_TIPO_VALOR_LUZ) {
        *slot_code = 0x02U; *measurement_code = 7U; return true;
    }
    return false;
}

static esp_err_t encode_sample(const tecla_configuracion_nodo_t *configuration,
                               const tecla_resultado_sensores_t *sample,
                               uint8_t *frame, size_t frame_capacity,
                               size_t *frame_len, uint32_t seq)
{
    if (configuration == NULL || sample == NULL || frame == NULL ||
        frame_len == NULL || sample->cantidad > TECLA_MAX_LECTURAS) {
        return ESP_ERR_INVALID_ARG;
    }
    if (configuration->estado_operativo != TECLA_NODO_OPERATIVO ||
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
    telemetry->command_config_revision_applied = 0U;
    telemetry->effective_mode = mode_to_wire(configuration->estado_operativo);
    telemetry->sample_interval_s = configuration->intervalo_lectura_s;
    telemetry->sample_uptime_ms = (uint64_t)esp_timer_get_time() / 1000U;
    telemetry->time_quality = 0U;
    telemetry->battery_percent = UINT8_MAX;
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
    uint32_t wake_seq)
{
    if (!s_radio_ready || !s_manifest_applied || wake_seq == 0U || wake_seq == UINT32_MAX)
        return ESP_ERR_INVALID_STATE;
    const uint32_t seq = wake_seq;
    uint8_t frame[TECLA_WIRE_V3_MAX_FRAME_SIZE];
    size_t frame_len = 0U;
    esp_err_t err = encode_sample(configuration, sample, frame, sizeof(frame),
                                  &frame_len, seq);
    if (err != ESP_OK) return err;

    tecla_ciclo_contexto_t cycle;
    if (!tecla_ciclo_iniciar(&cycle, TECLA_CICLO_MODO_OPERATIVO))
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
        err = esp_now_send(s_gateway_mac, cycle.frame_bytes, cycle.frame_len);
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
