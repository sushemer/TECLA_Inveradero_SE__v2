#include "../gateway_dispatch.h"
#include "../../../comun/operacion/ciclo_nodo.h"
#include "../../../nodo/src/power/retry_policy.h"
#include "../../../gateway/src/diagnosticos/monitor_rssi.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static const uint8_t k_node_mac[6] = {0x02U, 0x11U, 0x22U, 0x33U, 0x44U, 0x51U};
static const uint8_t k_unknown_mac[6] = {0x02U, 0x11U, 0x22U, 0x33U, 0x44U, 0x99U};

typedef struct {
    bool fail_send;
    unsigned successful_sends;
    uint8_t destination[6];
    uint8_t frame[TECLA_WIRE_V3_MAX_FRAME_SIZE];
    size_t frame_len;
} radio_mock_t;

static bool mock_radio_send(void *context, const uint8_t destination_mac[6],
                            const uint8_t *frame, size_t frame_len)
{
    radio_mock_t *radio = context;
    if (radio->fail_send || frame_len > sizeof(radio->frame)) return false;
    memcpy(radio->destination, destination_mac, sizeof(radio->destination));
    memcpy(radio->frame, frame, frame_len);
    radio->frame_len = frame_len;
    radio->successful_sends++;
    return true;
}

static tecla_wire_v3_binding_t registered_node(void)
{
    return (tecla_wire_v3_binding_t){
        .firmware_node_id = 42U,
        .mac = {0x02U, 0x11U, 0x22U, 0x33U, 0x44U, 0x51U},
    };
}

static void set_uuid(uint8_t boot_id[16], uint8_t seed)
{
    for (uint8_t i = 0U; i < 16U; ++i) boot_id[i] = (uint8_t)(seed + i);
    boot_id[6] = (uint8_t)((boot_id[6] & 0x0fU) | 0x40U);
    boot_id[8] = (uint8_t)((boot_id[8] & 0x3fU) | 0x80U);
}

static size_t make_telemetry(uint8_t *out, uint32_t node_id, uint32_t seq)
{
    tecla_wire_v3_header_t header = {
        .firmware_node_id = node_id,
        .seq = seq,
        .type = TECLA_WIRE_V3_TELEMETRY,
    };
    set_uuid(header.boot_id, 7U);
    tecla_wire_v3_message_t message = {0};
    message.telemetry.effective_mode = 1U;
    message.telemetry.sample_interval_s = 600U;
    message.telemetry.sample_uptime_ms = (uint64_t)seq * 600000U;
    message.telemetry.battery_percent = UINT8_MAX;
    message.telemetry.reading_count = 1U;
    message.telemetry.readings[0] =
        (tecla_wire_v3_reading_t){1U, 1U, 1U, 23.5f};
    size_t length = 0U;
    assert(tecla_wire_v3_encode_typed(&header, &message, out,
        TECLA_WIRE_V3_MAX_FRAME_SIZE, &length) == TECLA_WIRE_V3_OK);
    return length;
}

static size_t make_heartbeat(uint8_t *out, uint32_t node_id, uint32_t seq)
{
    tecla_wire_v3_header_t header = {
        .firmware_node_id = node_id,
        .seq = seq,
        .type = TECLA_WIRE_V3_HEARTBEAT,
    };
    set_uuid(header.boot_id, 21U);
    tecla_wire_v3_message_t message = {0};
    message.heartbeat.effective_mode = 1U;
    message.heartbeat.battery_millivolts = UINT16_MAX;
    message.heartbeat.battery_percent = UINT8_MAX;
    size_t length = 0U;
    assert(tecla_wire_v3_encode_typed(&header, &message, out,
        TECLA_WIRE_V3_MAX_FRAME_SIZE, &length) == TECLA_WIRE_V3_OK);
    return length;
}

static void test_internet_down_keeps_raw_frames_until_consumer_confirms(void)
{
    const tecla_wire_v3_binding_t binding = registered_node();
    tecla_wire_v3_gateway_dispatch_t gateway;
    radio_mock_t radio = {0};
    assert(tecla_wire_v3_gateway_dispatch_init(&gateway, &binding, 1U) ==
           TECLA_WIRE_V3_DISPATCH_ACCEPTED);

    uint8_t frame[TECLA_WIRE_V3_MAX_FRAME_SIZE];
    uint8_t expected_boot_id[16];
    set_uuid(expected_boot_id, 7U);
    for (uint32_t seq = 1U; seq <= 3U; ++seq) {
        const size_t length = make_telemetry(frame, binding.firmware_node_id, seq);
        /* API offline is represented by a consumer that does not ACK/remove. */
        assert(tecla_wire_v3_gateway_dispatch_frame(&gateway, k_node_mac,
            frame, length, mock_radio_send, &radio) == TECLA_WIRE_V3_DISPATCH_ACCEPTED);
    }
    assert(gateway.queue_count == 3U && gateway.overflow_count == 0U);
    tecla_wire_v3_buffered_telemetry_t head;
    assert(tecla_wire_v3_gateway_queue_peek_head(&gateway, &head) ==
           TECLA_WIRE_V3_DISPATCH_ACCEPTED);
    tecla_wire_v3_header_t header;
    tecla_wire_v3_frame_view_t view;
    assert(tecla_wire_v3_decode(head.frame, head.frame_len, &view) == TECLA_WIRE_V3_OK);
    assert(view.header.seq == 1U);

    /* Internet returns. The central consumer removes only after its success. */
    for (uint32_t expected_seq = 1U; expected_seq <= 3U; ++expected_seq) {
        assert(tecla_wire_v3_gateway_queue_peek_head(&gateway, &head) ==
               TECLA_WIRE_V3_DISPATCH_ACCEPTED);
        tecla_wire_v3_message_t message;
        assert(tecla_wire_v3_decode_typed(head.frame, head.frame_len, &header,
            &message) == TECLA_WIRE_V3_OK);
        assert(header.seq == expected_seq &&
               memcmp(header.boot_id, expected_boot_id,
                      sizeof(expected_boot_id)) == 0);
        assert(message.telemetry.sample_uptime_ms ==
               (uint64_t)expected_seq * UINT64_C(600000));
        assert(tecla_wire_v3_gateway_queue_ack_head(&gateway,
            binding.firmware_node_id, header.boot_id, header.seq) ==
            TECLA_WIRE_V3_DISPATCH_ACCEPTED);
    }
    assert(gateway.queue_count == 0U);

    /* Queue is volatile: power loss while offline loses pending frames. */
    const size_t length = make_telemetry(frame, binding.firmware_node_id, 4U);
    assert(tecla_wire_v3_gateway_dispatch_frame(&gateway, k_node_mac,
        frame, length, mock_radio_send, &radio) == TECLA_WIRE_V3_DISPATCH_ACCEPTED);
    assert(gateway.queue_count == 1U);
    tecla_wire_v3_gateway_dispatch_t restarted;
    assert(tecla_wire_v3_gateway_dispatch_init(&restarted, &binding, 1U) ==
           TECLA_WIRE_V3_DISPATCH_ACCEPTED);
    assert(restarted.queue_count == 0U);
}

static void test_full_offline_queue_evicts_oldest_pending_and_keeps_newest(void)
{
    const tecla_wire_v3_binding_t binding = registered_node();
    tecla_wire_v3_gateway_dispatch_t gateway;
    radio_mock_t radio = {0};
    uint8_t frame[TECLA_WIRE_V3_MAX_FRAME_SIZE];
    assert(tecla_wire_v3_gateway_dispatch_init(&gateway, &binding, 1U) ==
           TECLA_WIRE_V3_DISPATCH_ACCEPTED);

    for (uint32_t seq = 1U; seq <= TECLA_WIRE_V3_VOLATILE_QUEUE_CAPACITY + 1U; ++seq) {
        const size_t length = make_telemetry(frame, binding.firmware_node_id, seq);
        assert(tecla_wire_v3_gateway_dispatch_frame(&gateway, k_node_mac,
            frame, length, mock_radio_send, &radio) == TECLA_WIRE_V3_DISPATCH_ACCEPTED);
    }
    assert(gateway.queue_count == TECLA_WIRE_V3_VOLATILE_QUEUE_CAPACITY);
    assert(gateway.overflow_count == 1U);

    tecla_wire_v3_buffered_telemetry_t head;
    tecla_wire_v3_header_t header;
    tecla_wire_v3_frame_view_t view;
    assert(tecla_wire_v3_gateway_queue_peek_head(&gateway, &head) ==
           TECLA_WIRE_V3_DISPATCH_ACCEPTED);
    tecla_wire_v3_message_t message;
    assert(tecla_wire_v3_decode_typed(head.frame, head.frame_len, &header,
        &message) == TECLA_WIRE_V3_OK);
    assert(header.seq == 2U); /* Sequence 1 was the oldest and was lost. */
    assert(message.telemetry.sample_uptime_ms == UINT64_C(1200000));
    const tecla_wire_v3_buffered_telemetry_t *newest =
        &gateway.queue[gateway.queue_count - 1U];
    assert(tecla_wire_v3_decode(newest->frame, newest->frame_len, &view) ==
           TECLA_WIRE_V3_OK);
    assert(view.header.seq == TECLA_WIRE_V3_VOLATILE_QUEUE_CAPACITY + 1U);
}

static void test_unregistered_id_or_mac_is_rejected_without_radio_ack(void)
{
    const tecla_wire_v3_binding_t binding = registered_node();
    tecla_wire_v3_gateway_dispatch_t gateway;
    radio_mock_t radio = {0};
    uint8_t frame[TECLA_WIRE_V3_MAX_FRAME_SIZE];
    assert(tecla_wire_v3_gateway_dispatch_init(&gateway, &binding, 1U) ==
           TECLA_WIRE_V3_DISPATCH_ACCEPTED);

    size_t length = make_telemetry(frame, binding.firmware_node_id, 1U);
    assert(tecla_wire_v3_gateway_dispatch_frame(&gateway, k_unknown_mac,
        frame, length, mock_radio_send, &radio) == TECLA_WIRE_V3_DISPATCH_UNAUTHORIZED);
    length = make_telemetry(frame, 99U, 1U);
    assert(tecla_wire_v3_gateway_dispatch_frame(&gateway, k_node_mac,
        frame, length, mock_radio_send, &radio) == TECLA_WIRE_V3_DISPATCH_UNAUTHORIZED);
    length = make_heartbeat(frame, 99U, 1U);
    uint8_t action = 0U;
    uint8_t reason = 0U;
    assert(tecla_wire_v3_gateway_dispatch_management(&gateway, k_node_mac,
        frame, length, TECLA_WIRE_V3_REASON_NONE, 600U, &action, &reason,
        mock_radio_send, &radio) == TECLA_WIRE_V3_DISPATCH_UNAUTHORIZED);
    assert(gateway.queue_count == 0U && gateway.dropped_untrusted == 2U &&
           radio.successful_sends == 0U);
}

static void test_interleaved_registered_nodes_keep_fifo_arrival_order(void)
{
    const tecla_wire_v3_binding_t bindings[3] = {
        {.firmware_node_id = 42U, .mac = {0x02U, 0x11U, 0x22U, 0x33U, 0x44U, 0x51U}},
        {.firmware_node_id = 43U, .mac = {0x02U, 0x11U, 0x22U, 0x33U, 0x44U, 0x52U}},
        {.firmware_node_id = 44U, .mac = {0x02U, 0x11U, 0x22U, 0x33U, 0x44U, 0x53U}},
    };
    tecla_wire_v3_gateway_dispatch_t gateway;
    radio_mock_t radio = {0};
    assert(tecla_wire_v3_gateway_dispatch_init(&gateway, bindings, 3U) ==
           TECLA_WIRE_V3_DISPATCH_ACCEPTED);

    uint8_t frame[TECLA_WIRE_V3_MAX_FRAME_SIZE];
    for (uint32_t sequence = 1U; sequence <= 2U; ++sequence) {
        for (size_t node = 0U; node < 3U; ++node) {
            const size_t length = make_telemetry(frame,
                bindings[node].firmware_node_id, sequence);
            assert(tecla_wire_v3_gateway_dispatch_frame(&gateway,
                bindings[node].mac, frame, length, mock_radio_send, &radio) ==
                TECLA_WIRE_V3_DISPATCH_ACCEPTED);
        }
    }

    assert(gateway.queue_count == 6U && radio.successful_sends == 6U);
    for (uint32_t index = 0U; index < 6U; ++index) {
        tecla_wire_v3_buffered_telemetry_t head;
        tecla_wire_v3_frame_view_t view;
        assert(tecla_wire_v3_gateway_queue_peek_head(&gateway, &head) ==
               TECLA_WIRE_V3_DISPATCH_ACCEPTED);
        assert(tecla_wire_v3_decode(head.frame, head.frame_len, &view) ==
               TECLA_WIRE_V3_OK);
        const uint32_t expected_node = bindings[index % 3U].firmware_node_id;
        const uint32_t expected_seq = index / 3U + 1U;
        assert(view.header.firmware_node_id == expected_node &&
               view.header.seq == expected_seq);
        uint8_t boot_id[16];
        memcpy(boot_id, view.header.boot_id, sizeof(boot_id));
        assert(tecla_wire_v3_gateway_queue_ack_head(&gateway,
            expected_node, boot_id, expected_seq) ==
            TECLA_WIRE_V3_DISPATCH_ACCEPTED);
    }
    assert(gateway.queue_count == 0U);
}

static void test_registered_node_without_gateway_reply_sleeps_then_retries(void)
{
    const tecla_wire_v3_binding_t binding = registered_node();
    tecla_wire_v3_gateway_dispatch_t gateway;
    radio_mock_t radio = {.fail_send = true};
    uint8_t heartbeat[TECLA_WIRE_V3_MAX_FRAME_SIZE];
    uint8_t action = 0U;
    uint8_t reason = 0U;
    assert(tecla_wire_v3_gateway_dispatch_init(&gateway, &binding, 1U) ==
           TECLA_WIRE_V3_DISPATCH_ACCEPTED);
    const size_t heartbeat_len = make_heartbeat(heartbeat,
        binding.firmware_node_id, 1U);

    assert(tecla_wire_v3_gateway_dispatch_management(&gateway, k_node_mac,
        heartbeat, heartbeat_len, TECLA_WIRE_V3_REASON_NONE, 600U,
        &action, &reason, mock_radio_send, &radio) ==
        TECLA_WIRE_V3_DISPATCH_ACK_TX_FAILED);

    /* A retry of the same heartbeat gets the cached same response if radio
     * recovers while the node's bounded rendezvous window is still open. */
    radio.fail_send = false;
    assert(tecla_wire_v3_gateway_dispatch_management(&gateway, k_node_mac,
        heartbeat, heartbeat_len, TECLA_WIRE_V3_REASON_NONE, 600U,
        &action, &reason, mock_radio_send, &radio) ==
        TECLA_WIRE_V3_DISPATCH_DUPLICATE);
    uint8_t first_response[TECLA_WIRE_V3_MAX_FRAME_SIZE];
    const size_t first_response_len = radio.frame_len;
    memcpy(first_response, radio.frame, first_response_len);
    assert(tecla_wire_v3_gateway_dispatch_management(&gateway, k_node_mac,
        heartbeat, heartbeat_len, TECLA_WIRE_V3_REASON_NONE, 600U,
        &action, &reason, mock_radio_send, &radio) ==
        TECLA_WIRE_V3_DISPATCH_DUPLICATE);
    assert(radio.frame_len == first_response_len &&
           memcmp(first_response, radio.frame, first_response_len) == 0);

    /* If no reply arrives before the rendezvous deadline, the node must not
     * sample: it closes the cycle, sleeps, then opens a new management wake. */
    tecla_ciclo_contexto_t node;
    assert(tecla_ciclo_iniciar(&node, TECLA_CICLO_MODO_OPERATIVO));
    tecla_ciclo_entrada_t event = {.evento = TECLA_CICLO_EVENT_WAKE};
    tecla_ciclo_salida_t action_out = tecla_ciclo_procesar(&node, &event, 2U);
    assert(action_out.accion == TECLA_CICLO_ACCION_OPEN_MANAGEMENT);
    event = (tecla_ciclo_entrada_t){.evento = TECLA_CICLO_EVENT_MANAGEMENT_TIMEOUT};
    action_out = tecla_ciclo_procesar(&node, &event, 2U);
    assert(action_out.estado == TECLA_CICLO_SLEEP_DECISION &&
           action_out.accion != TECLA_CICLO_ACCION_READ_SENSORS);
    event = (tecla_ciclo_entrada_t){.evento = TECLA_CICLO_EVENT_SLEEP_AUTHORIZED};
    action_out = tecla_ciclo_procesar(&node, &event, 2U);
    assert(action_out.accion == TECLA_CICLO_ACCION_ENTER_DEEP_SLEEP);

    assert(tecla_node_retry_sleep_seconds(30U, 1U, 3U, 10U) == 3U);
    assert(tecla_node_retry_sleep_seconds(30U, 2U, 3U, 10U) == 6U);
    assert(tecla_node_retry_sleep_seconds(30U, 3U, 3U, 10U) == 12U);
    assert(tecla_node_retry_sleep_seconds(600U, 1U, 3U, 10U) == 60U);
    assert(tecla_node_retry_sleep_seconds(600U, 2U, 3U, 10U) == 120U);
    assert(tecla_node_retry_sleep_seconds(600U, 3U, 3U, 10U) == 240U);
    assert(tecla_node_retry_sleep_seconds(600U, 4U, 3U, 10U) == 0U);
    assert(tecla_rssi_stale_after_us(30U) == UINT64_C(36000000));
    assert(tecla_rssi_stale_after_us(600U) == UINT64_C(720000000));
    assert(tecla_rssi_stale_after_us(3600U) == UINT64_C(4320000000));
    event = (tecla_ciclo_entrada_t){.evento = TECLA_CICLO_EVENT_WAKE};
    action_out = tecla_ciclo_procesar(&node, &event, 2U);
    assert(action_out.accion == TECLA_CICLO_ACCION_OPEN_MANAGEMENT);
}

int main(void)
{
    test_internet_down_keeps_raw_frames_until_consumer_confirms();
    test_full_offline_queue_evicts_oldest_pending_and_keeps_newest();
    test_unregistered_id_or_mac_is_rejected_without_radio_ack();
    test_interleaved_registered_nodes_keep_fifo_arrival_order();
    test_registered_node_without_gateway_reply_sleeps_then_retries();
    puts("PASS connectivity failure scenarios: internet outage, volatile reboot loss, queue overflow, unregistered node, interleaved node burst, lost gateway response, bounded retry sleep");
    return 0;
}
