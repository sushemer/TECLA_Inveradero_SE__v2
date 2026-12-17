#include "../gateway_dispatch.h"
#include "../../../comun/operacion/ciclo_nodo.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    uint8_t destination[6];
    uint8_t frame[TECLA_WIRE_V3_MAX_FRAME_SIZE];
    size_t frame_len;
    unsigned sends;
    bool fail_send;
} mock_radio_t;

static bool mock_send(void *context, const uint8_t destination_mac[6],
                      const uint8_t *frame, size_t frame_len)
{
    mock_radio_t *radio = context;
    if (radio->fail_send || frame_len > sizeof(radio->frame)) return false;
    memcpy(radio->destination, destination_mac, sizeof(radio->destination));
    memcpy(radio->frame, frame, frame_len);
    radio->frame_len = frame_len;
    radio->sends++;
    return true;
}

static size_t make_telemetry_for_node(uint8_t *out, uint32_t firmware_node_id,
                                      uint32_t seq)
{
    tecla_wire_v3_header_t header = {
        .firmware_node_id = firmware_node_id,
        .seq = seq,
        .type = TECLA_WIRE_V3_TELEMETRY,
    };
    for (uint8_t i = 0U; i < 16U; ++i) header.boot_id[i] = (uint8_t)(i + 1U);
    header.boot_id[6] = (uint8_t)((header.boot_id[6] & 0x0fU) | 0x40U);
    header.boot_id[8] = (uint8_t)((header.boot_id[8] & 0x3fU) | 0x80U);

    tecla_wire_v3_message_t message = {0};
    message.telemetry.effective_mode = 1U;
    message.telemetry.sample_interval_s = 600U;
    message.telemetry.battery_percent = UINT8_MAX;
    message.telemetry.reading_count = 1U;
    message.telemetry.readings[0] = (tecla_wire_v3_reading_t){1U, 1U, 1U, 23.25f};
    size_t frame_len = 0U;
    assert(tecla_wire_v3_encode_typed(&header, &message, out,
        TECLA_WIRE_V3_MAX_FRAME_SIZE, &frame_len) == TECLA_WIRE_V3_OK);
    return frame_len;
}

static size_t make_telemetry(uint8_t *out, uint32_t seq)
{
    return make_telemetry_for_node(out, 42U, seq);
}

static void test_multiple_registered_nodes_burst_is_queued_in_fifo_order(void)
{
    tecla_wire_v3_binding_t bindings[TECLA_WIRE_V3_MAX_BINDINGS] = {0};
    for (uint8_t i = 0U; i < TECLA_WIRE_V3_MAX_BINDINGS; ++i) {
        bindings[i].firmware_node_id = 100U + i;
        bindings[i].mac[0] = 0x02U;
        bindings[i].mac[5] = (uint8_t)(i + 1U);
    }
    tecla_wire_v3_gateway_dispatch_t gateway;
    mock_radio_t radio = {0};
    assert(tecla_wire_v3_gateway_dispatch_init(&gateway, bindings,
        TECLA_WIRE_V3_MAX_BINDINGS) == TECLA_WIRE_V3_DISPATCH_ACCEPTED);

    uint8_t frame[TECLA_WIRE_V3_MAX_FRAME_SIZE];
    for (uint32_t sample = 1U; sample <= 5U; ++sample) {
        for (uint8_t node = 0U; node < TECLA_WIRE_V3_MAX_BINDINGS; ++node) {
            const size_t frame_len = make_telemetry_for_node(frame, 100U + node, sample);
            assert(tecla_wire_v3_gateway_dispatch_frame(&gateway, bindings[node].mac,
                frame, frame_len, mock_send, &radio) == TECLA_WIRE_V3_DISPATCH_ACCEPTED);
        }
    }

    tecla_wire_v3_buffered_telemetry_t snapshot[TECLA_WIRE_V3_VOLATILE_QUEUE_CAPACITY];
    uint8_t count = 0U;
    assert(tecla_wire_v3_gateway_queue_snapshot(&gateway, snapshot,
        TECLA_WIRE_V3_VOLATILE_QUEUE_CAPACITY, &count) == TECLA_WIRE_V3_DISPATCH_ACCEPTED);
    assert(count == TECLA_WIRE_V3_MAX_BINDINGS * 5U);
    for (uint8_t i = 0U; i < count; ++i) {
        tecla_wire_v3_frame_view_t view;
        assert(tecla_wire_v3_decode(snapshot[i].frame, snapshot[i].frame_len,
            &view) == TECLA_WIRE_V3_OK);
        assert(view.header.firmware_node_id ==
            100U + (i % TECLA_WIRE_V3_MAX_BINDINGS));
        assert(view.header.seq == 1U + (i / TECLA_WIRE_V3_MAX_BINDINGS));
    }
}

static size_t make_heartbeat(uint8_t *out, uint32_t seq, uint8_t mode)
{
    tecla_wire_v3_header_t header = {
        .firmware_node_id = 42U,
        .seq = seq,
        .type = TECLA_WIRE_V3_HEARTBEAT,
    };
    for (uint8_t i = 0U; i < 16U; ++i) header.boot_id[i] = (uint8_t)(i + 1U);
    header.boot_id[6] = (uint8_t)((header.boot_id[6] & 0x0fU) | 0x40U);
    header.boot_id[8] = (uint8_t)((header.boot_id[8] & 0x3fU) | 0x80U);
    tecla_wire_v3_message_t message = {0};
    message.heartbeat.effective_mode = mode;
    message.heartbeat.battery_millivolts = UINT16_MAX;
    message.heartbeat.battery_percent = UINT8_MAX;
    size_t frame_len = 0U;
    assert(tecla_wire_v3_encode_typed(&header, &message, out,
        TECLA_WIRE_V3_MAX_FRAME_SIZE, &frame_len) == TECLA_WIRE_V3_OK);
    return frame_len;
}

static size_t make_management_ack(uint8_t *out, uint32_t seq, uint8_t action,
                                  uint8_t stage, uint8_t reason)
{
    tecla_wire_v3_header_t header = {
        .firmware_node_id = 42U,
        .seq = seq,
        .type = TECLA_WIRE_V3_MANAGEMENT_ACK,
    };
    for (uint8_t i = 0U; i < 16U; ++i) header.boot_id[i] = (uint8_t)(i + 1U);
    header.boot_id[6] = (uint8_t)((header.boot_id[6] & 0x0fU) | 0x40U);
    header.boot_id[8] = (uint8_t)((header.boot_id[8] & 0x3fU) | 0x80U);
    tecla_wire_v3_message_t message = {0};
    message.management_ack.action = action;
    message.management_ack.stage = stage;
    message.management_ack.reason = reason;
    size_t frame_len = 0U;
    assert(tecla_wire_v3_encode_typed(&header, &message, out,
        TECLA_WIRE_V3_MAX_FRAME_SIZE, &frame_len) == TECLA_WIRE_V3_OK);
    return frame_len;
}

static void test_registered_wake_requests_sample_and_correlated_ack(void)
{
    static const uint8_t node_mac[6] = {0x02U, 0x10U, 0x20U, 0x30U, 0x40U, 0x50U};
    static const uint8_t other_mac[6] = {0x02U, 0x10U, 0x20U, 0x30U, 0x40U, 0x51U};
    const tecla_wire_v3_binding_t binding = {.firmware_node_id = 42U,
        .mac = {0x02U,0x10U,0x20U,0x30U,0x40U,0x50U}};
    tecla_wire_v3_gateway_dispatch_t gateway;
    mock_radio_t radio = {0};
    uint8_t heartbeat[TECLA_WIRE_V3_MAX_FRAME_SIZE];
    uint8_t ack[TECLA_WIRE_V3_MAX_FRAME_SIZE];
    tecla_wire_v3_header_t response_header;
    tecla_wire_v3_message_t response;
    tecla_wire_v3_header_t ack_header;
    tecla_wire_v3_management_ack_t parsed_ack;
    uint8_t dispatched_action = 0U;
    uint8_t dispatched_reason = 0U;

    assert(tecla_wire_v3_gateway_dispatch_init(&gateway, &binding, 1U) ==
           TECLA_WIRE_V3_DISPATCH_ACCEPTED);
    size_t heartbeat_len = make_heartbeat(heartbeat, 1U, 1U);
    assert(tecla_wire_v3_gateway_dispatch_management(&gateway, other_mac,
        heartbeat, heartbeat_len, TECLA_WIRE_V3_REASON_NONE, 600U,
        &dispatched_action, &dispatched_reason, mock_send, &radio) ==
        TECLA_WIRE_V3_DISPATCH_UNAUTHORIZED);
    assert(tecla_wire_v3_gateway_dispatch_management(&gateway, node_mac,
        heartbeat, heartbeat_len, TECLA_WIRE_V3_REASON_NONE, 600U,
        &dispatched_action, &dispatched_reason, mock_send, &radio) ==
        TECLA_WIRE_V3_DISPATCH_ACCEPTED);
    assert(dispatched_action == TECLA_WIRE_V3_SAMPLE_REQUEST &&
           dispatched_reason == TECLA_WIRE_V3_REASON_NONE);
    assert(radio.sends == 1U && memcmp(radio.destination, node_mac, 6U) == 0);
    assert(tecla_wire_v3_decode_typed(radio.frame, radio.frame_len,
        &response_header, &response) == TECLA_WIRE_V3_OK);
    assert(response_header.type == TECLA_WIRE_V3_MANAGEMENT_RESPONSE &&
           response_header.firmware_node_id == 42U && response_header.seq == 1U &&
           response.management_response.action == TECLA_WIRE_V3_SAMPLE_REQUEST &&
           response.management_response.reason == TECLA_WIRE_V3_REASON_NONE);

    uint8_t response_copy[TECLA_WIRE_V3_MAX_FRAME_SIZE];
    const size_t response_len = radio.frame_len;
    memcpy(response_copy, radio.frame, response_len);
    assert(tecla_wire_v3_gateway_dispatch_management(&gateway, node_mac,
        heartbeat, heartbeat_len, TECLA_WIRE_V3_REASON_SAMPLE_NOT_DUE, 600U,
        &dispatched_action, &dispatched_reason, mock_send, &radio) ==
        TECLA_WIRE_V3_DISPATCH_DUPLICATE);
    assert(dispatched_action == TECLA_WIRE_V3_SAMPLE_REQUEST &&
           dispatched_reason == TECLA_WIRE_V3_REASON_NONE);
    assert(radio.frame_len == response_len &&
           memcmp(response_copy, radio.frame, response_len) == 0);

    const size_t ack_len = make_management_ack(ack, 1U,
        TECLA_WIRE_V3_SAMPLE_REQUEST, TECLA_WIRE_V3_MANAGEMENT_ACK_RECEIVED,
        TECLA_WIRE_V3_REASON_NONE);
    assert(tecla_wire_v3_gateway_accept_management_ack(&gateway, node_mac,
        ack, ack_len, &ack_header, &parsed_ack) == TECLA_WIRE_V3_DISPATCH_ACCEPTED);
    assert(ack_header.seq == 1U && parsed_ack.action == TECLA_WIRE_V3_SAMPLE_REQUEST);
    assert(tecla_wire_v3_gateway_accept_management_ack(&gateway, node_mac,
        ack, ack_len, &ack_header, &parsed_ack) == TECLA_WIRE_V3_DISPATCH_ACCEPTED);

    size_t heartbeat_2_len = make_heartbeat(heartbeat, 2U, 1U);
    uint8_t heartbeat_2[TECLA_WIRE_V3_MAX_FRAME_SIZE];
    memcpy(heartbeat_2, heartbeat, heartbeat_2_len);
    assert(tecla_wire_v3_gateway_dispatch_management(&gateway, node_mac,
        heartbeat, heartbeat_2_len, TECLA_WIRE_V3_REASON_SAMPLE_NOT_DUE, 600U,
        &dispatched_action, &dispatched_reason, mock_send, &radio) ==
        TECLA_WIRE_V3_DISPATCH_ACCEPTED);
    assert(tecla_wire_v3_decode_typed(radio.frame, radio.frame_len,
        &response_header, &response) == TECLA_WIRE_V3_OK);
    assert(response.management_response.action == TECLA_WIRE_V3_SAMPLE_SKIP &&
           response.management_response.reason == TECLA_WIRE_V3_REASON_SAMPLE_NOT_DUE);
    const size_t stale_ack_len = make_management_ack(ack, 1U,
        TECLA_WIRE_V3_SAMPLE_REQUEST, TECLA_WIRE_V3_MANAGEMENT_ACK_RECEIVED,
        TECLA_WIRE_V3_REASON_NONE);
    assert(tecla_wire_v3_gateway_accept_management_ack(&gateway, node_mac,
        ack, stale_ack_len, &ack_header, &parsed_ack) ==
        TECLA_WIRE_V3_DISPATCH_ACK_MISMATCH);

    size_t maintenance_len = make_heartbeat(heartbeat, 3U, 3U);
    assert(tecla_wire_v3_gateway_dispatch_management(&gateway, node_mac,
        heartbeat, maintenance_len, TECLA_WIRE_V3_REASON_NONE, 600U,
        &dispatched_action, &dispatched_reason, mock_send, &radio) ==
        TECLA_WIRE_V3_DISPATCH_ACCEPTED);
    assert(tecla_wire_v3_decode_typed(radio.frame, radio.frame_len,
        &response_header, &response) == TECLA_WIRE_V3_OK);
    assert(response.management_response.action == TECLA_WIRE_V3_SAMPLE_REQUEST &&
           response.management_response.reason == TECLA_WIRE_V3_REASON_NONE);

    size_t inactive_len = make_heartbeat(heartbeat, 4U, 2U);
    assert(tecla_wire_v3_gateway_dispatch_management(&gateway, node_mac,
        heartbeat, inactive_len, TECLA_WIRE_V3_REASON_NONE, 600U,
        &dispatched_action, &dispatched_reason, mock_send, &radio) ==
        TECLA_WIRE_V3_DISPATCH_ACCEPTED);
    assert(tecla_wire_v3_decode_typed(radio.frame, radio.frame_len,
        &response_header, &response) == TECLA_WIRE_V3_OK);
    assert(response.management_response.action == TECLA_WIRE_V3_SAMPLE_SKIP &&
           response.management_response.reason == TECLA_WIRE_V3_REASON_NODE_INACTIVE);

    size_t server_maintenance_len = make_heartbeat(heartbeat, 5U, 1U);
    assert(tecla_wire_v3_gateway_dispatch_management(&gateway, node_mac,
        heartbeat, server_maintenance_len, TECLA_WIRE_V3_REASON_NODE_MAINTENANCE, 600U,
        &dispatched_action, &dispatched_reason, mock_send, &radio) ==
        TECLA_WIRE_V3_DISPATCH_ACCEPTED);
    assert(tecla_wire_v3_decode_typed(radio.frame, radio.frame_len,
        &response_header, &response) == TECLA_WIRE_V3_OK);
    assert(response.management_response.action == TECLA_WIRE_V3_SAMPLE_SKIP &&
           response.management_response.reason == TECLA_WIRE_V3_REASON_NODE_MAINTENANCE);
    assert(tecla_wire_v3_gateway_dispatch_management(&gateway, node_mac,
        heartbeat, server_maintenance_len, UINT8_MAX, 600U, &dispatched_action,
        &dispatched_reason, mock_send, &radio) ==
        TECLA_WIRE_V3_DISPATCH_INVALID_ARGUMENT);

    size_t command_pending_len = make_heartbeat(heartbeat, 6U, 1U);
    assert(tecla_wire_v3_gateway_dispatch_management(&gateway, node_mac,
        heartbeat, command_pending_len, TECLA_WIRE_V3_REASON_COMMAND_PENDING, 600U,
        &dispatched_action, &dispatched_reason, mock_send, &radio) ==
        TECLA_WIRE_V3_DISPATCH_ACCEPTED);
    assert(tecla_wire_v3_decode_typed(radio.frame, radio.frame_len,
        &response_header, &response) == TECLA_WIRE_V3_OK);
    assert(response.management_response.action == TECLA_WIRE_V3_SAMPLE_SKIP &&
           response.management_response.reason == TECLA_WIRE_V3_REASON_COMMAND_PENDING);

    size_t fast_test_len = make_heartbeat(heartbeat, 7U, 1U);
    assert(tecla_wire_v3_gateway_dispatch_management(&gateway, node_mac,
        heartbeat, fast_test_len, TECLA_WIRE_V3_REASON_NONE, 30U,
        &dispatched_action, &dispatched_reason, mock_send, &radio) ==
        TECLA_WIRE_V3_DISPATCH_ACCEPTED);
    assert(tecla_wire_v3_decode_typed(radio.frame, radio.frame_len,
        &response_header, &response) == TECLA_WIRE_V3_OK);
    assert(response.management_response.action == TECLA_WIRE_V3_SAMPLE_REQUEST &&
           response.management_response.next_wake_interval_s == 30U);
    assert(tecla_wire_v3_gateway_dispatch_management(&gateway, node_mac,
        heartbeat, fast_test_len, TECLA_WIRE_V3_REASON_NONE, 29U,
        &dispatched_action, &dispatched_reason, mock_send, &radio) ==
        TECLA_WIRE_V3_DISPATCH_INVALID_ARGUMENT);
    assert(tecla_wire_v3_gateway_dispatch_management(&gateway, node_mac,
        heartbeat, fast_test_len, TECLA_WIRE_V3_REASON_NONE, 86401U,
        &dispatched_action, &dispatched_reason, mock_send, &radio) ==
        TECLA_WIRE_V3_DISPATCH_INVALID_ARGUMENT);

    assert(tecla_wire_v3_gateway_dispatch_management(&gateway, node_mac,
        heartbeat_2, heartbeat_2_len, TECLA_WIRE_V3_REASON_NONE, 600U,
        &dispatched_action, &dispatched_reason, mock_send, &radio) ==
        TECLA_WIRE_V3_DISPATCH_STALE_SEQUENCE);
}

static void ack_matches(const mock_radio_t *radio, uint32_t seq, uint8_t scope,
                        uint8_t reason)
{
    tecla_wire_v3_frame_view_t view;
    tecla_wire_v3_message_t message;
    tecla_wire_v3_header_t header;
    assert(tecla_wire_v3_decode(radio->frame, radio->frame_len, &view) == TECLA_WIRE_V3_OK);
    assert(view.header.type == TECLA_WIRE_V3_TELEMETRY_ACK &&
           view.header.firmware_node_id == 42U && view.header.seq == seq);
    assert(tecla_wire_v3_decode_typed(radio->frame, radio->frame_len, &header,
                                      &message) == TECLA_WIRE_V3_OK);
    assert(message.telemetry_ack.scope == scope && message.telemetry_ack.reason == reason);
}

static void test_timeout_retry_reuses_identical_frame(void)
{
    static const uint8_t node_mac[6] = {0x02U, 0x10U, 0x20U, 0x30U, 0x40U, 0x50U};
    const tecla_wire_v3_binding_t binding = {.firmware_node_id = 42U,
                                              .mac = {0x02U,0x10U,0x20U,0x30U,0x40U,0x50U}};
    tecla_wire_v3_gateway_dispatch_t gateway;
    mock_radio_t radio = {.fail_send = true};
    uint8_t frame[TECLA_WIRE_V3_MAX_FRAME_SIZE];
    const size_t frame_len = make_telemetry(frame, 77U);
    tecla_ciclo_contexto_t cycle;
    const uint8_t boot_id[16] = {1U,2U,3U,4U,5U,6U,0x47U,8U,0x89U,
                                 10U,11U,12U,13U,14U,15U,16U};

    assert(tecla_wire_v3_gateway_dispatch_init(&gateway, &binding, 1U) ==
           TECLA_WIRE_V3_DISPATCH_ACCEPTED);
    assert(tecla_ciclo_iniciar(&cycle, TECLA_CICLO_MODO_OPERATIVO));
    tecla_ciclo_entrada_t event = {.evento = TECLA_CICLO_EVENT_WAKE};
    assert(tecla_ciclo_procesar(&cycle, &event, 1U).accion ==
           TECLA_CICLO_ACCION_OPEN_MANAGEMENT);
    event = (tecla_ciclo_entrada_t){.evento = TECLA_CICLO_EVENT_MANAGEMENT_DONE,
                                    .muestreo_debido = true};
    assert(tecla_ciclo_procesar(&cycle, &event, 1U).accion ==
           TECLA_CICLO_ACCION_READ_SENSORS);
    event = (tecla_ciclo_entrada_t){.evento = TECLA_CICLO_EVENT_SAMPLE_READY,
        .boot_id = boot_id, .seq = 77U, .frame_bytes = frame, .frame_len = frame_len};
    assert(tecla_ciclo_procesar(&cycle, &event, 1U).accion ==
           TECLA_CICLO_ACCION_SEND_FRAME);
    uint8_t original[TECLA_WIRE_V3_MAX_FRAME_SIZE];
    const uint16_t original_len = cycle.frame_len;
    memcpy(original, cycle.frame_bytes, original_len);

    assert(tecla_wire_v3_gateway_dispatch_frame(&gateway, node_mac, frame, frame_len,
        mock_send, &radio) == TECLA_WIRE_V3_DISPATCH_ACK_TX_FAILED);
    event = (tecla_ciclo_entrada_t){.evento = TECLA_CICLO_EVENT_TX_CALLBACK_OK,
                                    .intento_radio = 1U};
    (void)tecla_ciclo_procesar(&cycle, &event, 1U);
    event = (tecla_ciclo_entrada_t){.evento = TECLA_CICLO_EVENT_ACK_TIMEOUT,
                                    .intento_radio = 1U};
    tecla_ciclo_salida_t action = tecla_ciclo_procesar(&cycle, &event, 1U);
    assert(action.accion == TECLA_CICLO_ACCION_WAIT_RETRY_BACKOFF);
    event = (tecla_ciclo_entrada_t){.evento = TECLA_CICLO_EVENT_RETRY_DELAY_DONE,
                                    .intento_radio = 2U};
    action = tecla_ciclo_procesar(&cycle, &event, 1U);
    assert(action.accion == TECLA_CICLO_ACCION_SEND_FRAME);
    assert(cycle.frame_len == original_len &&
           memcmp(cycle.frame_bytes, original, original_len) == 0);

    radio.fail_send = false;
    assert(tecla_wire_v3_gateway_dispatch_frame(&gateway, node_mac,
        cycle.frame_bytes, cycle.frame_len, mock_send, &radio) ==
        TECLA_WIRE_V3_DISPATCH_DUPLICATE);
    ack_matches(&radio, 77U, 1U, 0U);
    event = (tecla_ciclo_entrada_t){.evento = TECLA_CICLO_EVENT_APP_ACK,
                                    .boot_id = boot_id, .seq = 77U};
    action = tecla_ciclo_procesar(&cycle, &event, 1U);
    assert(action.estado == TECLA_CICLO_SLEEP_DECISION);
}

static void test_maintenance_cycle_can_read_diagnostic_samples(void)
{
    tecla_ciclo_contexto_t cycle;
    assert(tecla_ciclo_iniciar(&cycle, TECLA_CICLO_MODO_MANTENIMIENTO));
    tecla_ciclo_entrada_t event = {.evento = TECLA_CICLO_EVENT_WAKE};
    assert(tecla_ciclo_procesar(&cycle, &event, 1U).accion ==
           TECLA_CICLO_ACCION_OPEN_MANAGEMENT);
    event = (tecla_ciclo_entrada_t){.evento = TECLA_CICLO_EVENT_MANAGEMENT_DONE,
                                    .muestreo_debido = true};
    assert(tecla_ciclo_procesar(&cycle, &event, 1U).accion ==
           TECLA_CICLO_ACCION_READ_SENSORS);
}

static void test_manifest_binding_update_keeps_buffer_and_replaces_allowlist(void)
{
    const uint8_t old_mac[6] = {0x02U,0x10U,0x20U,0x30U,0x40U,0x50U};
    const uint8_t new_mac[6] = {0x02U,0x10U,0x20U,0x30U,0x40U,0x51U};
    const tecla_wire_v3_binding_t old_binding = {.firmware_node_id = 42U,
        .mac = {0x02U,0x10U,0x20U,0x30U,0x40U,0x50U}};
    const tecla_wire_v3_binding_t new_binding = {.firmware_node_id = 42U,
        .mac = {0x02U,0x10U,0x20U,0x30U,0x40U,0x51U}};
    tecla_wire_v3_gateway_dispatch_t gateway;
    mock_radio_t radio = {0};
    uint8_t frame[TECLA_WIRE_V3_MAX_FRAME_SIZE];
    const size_t frame_len = make_telemetry(frame, 1U);
    assert(tecla_wire_v3_gateway_dispatch_init(&gateway, &old_binding, 1U) ==
           TECLA_WIRE_V3_DISPATCH_ACCEPTED);
    assert(tecla_wire_v3_gateway_dispatch_frame(&gateway, old_mac, frame, frame_len,
        mock_send, &radio) == TECLA_WIRE_V3_DISPATCH_ACCEPTED);
    gateway.overflow_count = 7U;

    assert(tecla_wire_v3_gateway_dispatch_set_bindings(&gateway, &new_binding, 1U) ==
           TECLA_WIRE_V3_DISPATCH_ACCEPTED);
    assert(gateway.queue_count == 1U && gateway.overflow_count == 7U);
    const tecla_wire_v3_binding_t multicast_binding = {.firmware_node_id = 99U,
        .mac = {0x01U,0x10U,0x20U,0x30U,0x40U,0x50U}};
    assert(tecla_wire_v3_gateway_dispatch_set_bindings(&gateway, &multicast_binding, 1U) ==
           TECLA_WIRE_V3_DISPATCH_CONFIG_ERROR);
    assert(gateway.binding_count == 1U && gateway.bindings[0].firmware_node_id == 42U &&
           memcmp(gateway.bindings[0].mac, new_mac, sizeof(new_mac)) == 0);
    assert(tecla_wire_v3_gateway_dispatch_frame(&gateway, old_mac, frame, frame_len,
        mock_send, &radio) == TECLA_WIRE_V3_DISPATCH_UNAUTHORIZED);
    assert(gateway.queue_count == 1U);
    assert(tecla_wire_v3_gateway_dispatch_frame(&gateway, new_mac, frame, frame_len,
        mock_send, &radio) == TECLA_WIRE_V3_DISPATCH_DUPLICATE);
    assert(gateway.queue_count == 1U);
}

static void test_node_is_identified_by_mac_and_frame_id_is_rewritten(void)
{
    /* Placa de reemplazo: guarda el ID 4, pero el manifiesto vincula su MAC al ID 5. */
    const tecla_wire_v3_binding_t binding = {.firmware_node_id = 5U,
                                              .mac = {0x38U,0x3EU,0x51U,0x70U,0x78U,0x2CU}};
    static const uint8_t unknown_mac[6] = {0x38U,0x3EU,0x51U,0x70U,0x78U,0x2DU};
    tecla_wire_v3_gateway_dispatch_t gateway;
    assert(tecla_wire_v3_gateway_dispatch_init(&gateway, &binding, 1U) ==
           TECLA_WIRE_V3_DISPATCH_ACCEPTED);
    mock_radio_t radio = {0};
    uint8_t frame[TECLA_WIRE_V3_MAX_FRAME_SIZE];
    const size_t frame_len = make_telemetry_for_node(frame, 4U, 1U);

    uint32_t bound = 0U, reported = 0U;
    uint8_t untouched[TECLA_WIRE_V3_MAX_FRAME_SIZE];
    memcpy(untouched, frame, frame_len);
    assert(!tecla_wire_v3_gateway_resolve_by_mac(&gateway, unknown_mac, untouched, frame_len,
        &bound, &reported));
    assert(bound == 0U && reported == 4U && memcmp(untouched, frame, frame_len) == 0);

    assert(tecla_wire_v3_gateway_dispatch_frame(&gateway, binding.mac, frame, frame_len,
        mock_send, &radio) == TECLA_WIRE_V3_DISPATCH_UNAUTHORIZED);
    assert(tecla_wire_v3_gateway_resolve_by_mac(&gateway, binding.mac, frame, frame_len,
        &bound, &reported));
    assert(bound == 5U && reported == 4U);
    tecla_wire_v3_frame_view_t view;
    assert(tecla_wire_v3_decode(frame, frame_len, &view) == TECLA_WIRE_V3_OK);
    assert(view.header.firmware_node_id == 5U);
    assert(tecla_wire_v3_gateway_dispatch_frame(&gateway, binding.mac, frame, frame_len,
        mock_send, &radio) == TECLA_WIRE_V3_DISPATCH_ACCEPTED);
    assert(radio.sends == 1U && memcmp(radio.destination, binding.mac, 6U) == 0);
    assert(tecla_wire_v3_decode(radio.frame, radio.frame_len, &view) == TECLA_WIRE_V3_OK);
    assert(view.header.firmware_node_id == 5U);

    /* Si el ID ya coincide no se modifica nada. */
    const size_t same_len = make_telemetry_for_node(frame, 5U, 2U);
    memcpy(untouched, frame, same_len);
    assert(tecla_wire_v3_gateway_resolve_by_mac(&gateway, binding.mac, frame, same_len,
        &bound, &reported));
    assert(reported == 5U && memcmp(untouched, frame, same_len) == 0);
    assert(tecla_wire_v3_set_frame_node_id(frame, same_len, 0U) == TECLA_WIRE_V3_ERR_FIELD);
}

int main(void)
{
    test_node_is_identified_by_mac_and_frame_id_is_rewritten();
    test_multiple_registered_nodes_burst_is_queued_in_fifo_order();
    test_registered_wake_requests_sample_and_correlated_ack();
    test_timeout_retry_reuses_identical_frame();
    test_maintenance_cycle_can_read_diagnostic_samples();
    test_manifest_binding_update_keeps_buffer_and_replaces_allowlist();
    static const uint8_t node_mac[6] = {0x02U, 0x10U, 0x20U, 0x30U, 0x40U, 0x50U};
    static const uint8_t other_mac[6] = {0x02U, 0x10U, 0x20U, 0x30U, 0x40U, 0x51U};
    const tecla_wire_v3_binding_t binding = {.firmware_node_id = 42U,
                                              .mac = {0x02U,0x10U,0x20U,0x30U,0x40U,0x50U}};
    tecla_wire_v3_gateway_dispatch_t gateway;
    assert(tecla_wire_v3_gateway_dispatch_init(&gateway, &binding, 1U) ==
           TECLA_WIRE_V3_DISPATCH_ACCEPTED);
    mock_radio_t radio = {0};
    uint8_t frame[TECLA_WIRE_V3_MAX_FRAME_SIZE];
    const size_t frame_len = make_telemetry(frame, 1U);

    assert(tecla_wire_v3_gateway_dispatch_frame(&gateway, other_mac, frame, frame_len,
        mock_send, &radio) == TECLA_WIRE_V3_DISPATCH_UNAUTHORIZED);
    assert(radio.sends == 0U && gateway.queue_count == 0U);

    tecla_ciclo_contexto_t node_cycle;
    tecla_ciclo_salida_t action;
    const uint8_t boot_id[16] = {1U,2U,3U,4U,5U,6U,0x47U,8U,0x89U,
                                 10U,11U,12U,13U,14U,15U,16U};
    assert(tecla_ciclo_iniciar(&node_cycle, TECLA_CICLO_MODO_OPERATIVO));
    tecla_ciclo_entrada_t node_event = {.evento = TECLA_CICLO_EVENT_WAKE};
    action = tecla_ciclo_procesar(&node_cycle, &node_event, 1U);
    assert(action.accion == TECLA_CICLO_ACCION_OPEN_MANAGEMENT);
    node_event = (tecla_ciclo_entrada_t){.evento = TECLA_CICLO_EVENT_MANAGEMENT_DONE,
                                         .muestreo_debido = true};
    action = tecla_ciclo_procesar(&node_cycle, &node_event, 1U);
    assert(action.accion == TECLA_CICLO_ACCION_READ_SENSORS);
    node_event = (tecla_ciclo_entrada_t){.evento = TECLA_CICLO_EVENT_SAMPLE_READY,
        .boot_id = boot_id, .seq = 1U, .frame_bytes = frame, .frame_len = frame_len};
    action = tecla_ciclo_procesar(&node_cycle, &node_event, 1U);
    assert(action.accion == TECLA_CICLO_ACCION_SEND_FRAME);

    assert(tecla_wire_v3_gateway_dispatch_frame(&gateway, node_mac, frame, frame_len,
        mock_send, &radio) == TECLA_WIRE_V3_DISPATCH_ACCEPTED);
    ack_matches(&radio, 1U, 1U, 0U); /* LOCAL_VOLATILE_BUFFERED */
    assert(memcmp(radio.destination, node_mac, sizeof(node_mac)) == 0);
    node_event = (tecla_ciclo_entrada_t){.evento = TECLA_CICLO_EVENT_TX_CALLBACK_OK,
                                         .intento_radio = 1U};
    action = tecla_ciclo_procesar(&node_cycle, &node_event, 1U);
    assert(action.estado == TECLA_CICLO_WAIT_ACK); /* MAC callback is not app ACK. */
    tecla_wire_v3_frame_view_t ack_view;
    assert(tecla_wire_v3_decode(radio.frame, radio.frame_len, &ack_view) == TECLA_WIRE_V3_OK);
    node_event = (tecla_ciclo_entrada_t){.evento = TECLA_CICLO_EVENT_APP_ACK,
        .boot_id = ack_view.header.boot_id, .seq = ack_view.header.seq};
    action = tecla_ciclo_procesar(&node_cycle, &node_event, 1U);
    assert(action.estado == TECLA_CICLO_SLEEP_DECISION);

    assert(tecla_wire_v3_gateway_dispatch_frame(&gateway, node_mac, frame, frame_len,
        mock_send, &radio) == TECLA_WIRE_V3_DISPATCH_DUPLICATE);
    ack_matches(&radio, 1U, 1U, 0U);
    assert(gateway.queue_count == 1U && radio.sends == 2U);

    uint8_t altered[TECLA_WIRE_V3_MAX_FRAME_SIZE];
    memcpy(altered, frame, frame_len);
    altered[frame_len - 1U] ^= 1U;
    assert(tecla_wire_v3_gateway_dispatch_frame(&gateway, node_mac, altered, frame_len,
        mock_send, &radio) == TECLA_WIRE_V3_DISPATCH_SEQUENCE_CONFLICT);
    assert(gateway.conflicting_duplicate_count == 1U && radio.sends == 2U);

    for (uint32_t seq = 2U; seq <= TECLA_WIRE_V3_VOLATILE_QUEUE_CAPACITY; ++seq) {
        const size_t next_len = make_telemetry(frame, seq);
        assert(tecla_wire_v3_gateway_dispatch_frame(&gateway, node_mac, frame, next_len,
            mock_send, &radio) == TECLA_WIRE_V3_DISPATCH_ACCEPTED);
    }
    tecla_wire_v3_buffered_telemetry_t head;
    assert(tecla_wire_v3_gateway_queue_peek_head(&gateway, &head) ==
           TECLA_WIRE_V3_DISPATCH_ACCEPTED);
    tecla_wire_v3_frame_view_t head_view;
    assert(tecla_wire_v3_decode(head.frame, head.frame_len, &head_view) == TECLA_WIRE_V3_OK);
    assert(tecla_wire_v3_gateway_queue_set_head_in_flight(&gateway, 42U,
        head_view.header.boot_id, head_view.header.seq, true) ==
        TECLA_WIRE_V3_DISPATCH_ACCEPTED);
    const uint32_t next_seq_after_full = TECLA_WIRE_V3_VOLATILE_QUEUE_CAPACITY + 1U;
    const size_t full_len = make_telemetry(frame, next_seq_after_full);
    assert(tecla_wire_v3_gateway_dispatch_frame(&gateway, node_mac, frame, full_len,
        mock_send, &radio) == TECLA_WIRE_V3_DISPATCH_ACCEPTED);
    ack_matches(&radio, next_seq_after_full, 1U, 0U);
    assert(gateway.queue_count == TECLA_WIRE_V3_VOLATILE_QUEUE_CAPACITY &&
           gateway.overflow_count == 1U);

    assert(tecla_wire_v3_gateway_queue_peek_head(&gateway, &head) ==
           TECLA_WIRE_V3_DISPATCH_ACCEPTED);
    assert(tecla_wire_v3_decode(head.frame, head.frame_len, &head_view) == TECLA_WIRE_V3_OK);
    assert(head_view.header.seq == 1U); /* No se descarta la petición que ya está en curso. */
    const uint8_t wrong_boot[16] = {0};
    assert(tecla_wire_v3_gateway_queue_ack_head(&gateway, 42U, wrong_boot, 1U) ==
           TECLA_WIRE_V3_DISPATCH_HEAD_MISMATCH);
    assert(gateway.queue_count == TECLA_WIRE_V3_VOLATILE_QUEUE_CAPACITY);
    assert(tecla_wire_v3_gateway_queue_ack_head(&gateway, 42U, head_view.header.boot_id,
        head_view.header.seq) == TECLA_WIRE_V3_DISPATCH_ACCEPTED);
    assert(!gateway.queue_head_in_flight);
    assert(gateway.queue_count == TECLA_WIRE_V3_VOLATILE_QUEUE_CAPACITY - 1U);

    const size_t retry_len = make_telemetry(frame, next_seq_after_full);
    assert(tecla_wire_v3_gateway_dispatch_frame(&gateway, node_mac, frame, retry_len,
        mock_send, &radio) == TECLA_WIRE_V3_DISPATCH_DUPLICATE);
    ack_matches(&radio, next_seq_after_full, 1U, 0U);
    tecla_wire_v3_buffered_telemetry_t snapshot[TECLA_WIRE_V3_VOLATILE_QUEUE_CAPACITY] = {0};
    uint8_t snapshot_count = 0U;
    assert(tecla_wire_v3_gateway_queue_snapshot(&gateway, snapshot,
        TECLA_WIRE_V3_VOLATILE_QUEUE_CAPACITY, &snapshot_count) ==
        TECLA_WIRE_V3_DISPATCH_ACCEPTED);
    assert(snapshot_count == TECLA_WIRE_V3_VOLATILE_QUEUE_CAPACITY - 1U);
    assert(tecla_wire_v3_gateway_queue_peek_head(&gateway, &head) ==
           TECLA_WIRE_V3_DISPATCH_ACCEPTED);
    assert(tecla_wire_v3_decode(head.frame, head.frame_len, &head_view) == TECLA_WIRE_V3_OK);
    assert(head_view.header.seq == 3U); /* La más antigua no enviada fue retirada. */

    const size_t final_len = make_telemetry(frame, next_seq_after_full + 1U);
    assert(tecla_wire_v3_gateway_dispatch_frame(&gateway, node_mac, frame, final_len,
        mock_send, &radio) == TECLA_WIRE_V3_DISPATCH_ACCEPTED);
    assert(gateway.queue_count == TECLA_WIRE_V3_VOLATILE_QUEUE_CAPACITY &&
           gateway.overflow_count == 1U);

    assert(tecla_wire_v3_gateway_dispatch_init(&gateway, &binding, 1U) ==
           TECLA_WIRE_V3_DISPATCH_ACCEPTED);
    for (uint32_t seq = 1U; seq <= TECLA_WIRE_V3_VOLATILE_QUEUE_CAPACITY; ++seq) {
        const size_t next_len = make_telemetry(frame, seq);
        assert(tecla_wire_v3_gateway_dispatch_frame(&gateway, node_mac, frame, next_len,
            mock_send, &radio) == TECLA_WIRE_V3_DISPATCH_ACCEPTED);
    }
    const size_t overflow_len = make_telemetry(frame,
        TECLA_WIRE_V3_VOLATILE_QUEUE_CAPACITY + 1U);
    assert(tecla_wire_v3_gateway_dispatch_frame(&gateway, node_mac, frame,
        overflow_len, mock_send, &radio) == TECLA_WIRE_V3_DISPATCH_ACCEPTED);
    assert(tecla_wire_v3_gateway_queue_peek_head(&gateway, &head) ==
           TECLA_WIRE_V3_DISPATCH_ACCEPTED);
    assert(tecla_wire_v3_decode(head.frame, head.frame_len, &head_view) == TECLA_WIRE_V3_OK);
    assert(head_view.header.seq == 2U && gateway.overflow_count == 1U);

    puts("PASS dispatch keeps an in-flight API head and evicts oldest unsent telemetry");
    return 0;
}
