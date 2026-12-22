#include "gateway_dispatch.h"

#include <string.h>

static bool mac_is_zero(const uint8_t mac[TECLA_WIRE_V3_MAC_BYTES])
{
    uint8_t aggregate = 0U;
    for (size_t i = 0U; i < TECLA_WIRE_V3_MAC_BYTES; ++i) aggregate |= mac[i];
    return aggregate == 0U;
}

static bool mac_is_unicast(const uint8_t mac[TECLA_WIRE_V3_MAC_BYTES])
{
    return !mac_is_zero(mac) && (mac[0] & 1U) == 0U;
}

static bool binding_matches(const tecla_wire_v3_gateway_dispatch_t *gateway,
                            uint32_t firmware_node_id,
                            const uint8_t source_mac[TECLA_WIRE_V3_MAC_BYTES])
{
    for (uint8_t i = 0U; i < gateway->binding_count; ++i) {
        const tecla_wire_v3_binding_t *binding = &gateway->bindings[i];
        if (binding->firmware_node_id == firmware_node_id &&
            memcmp(binding->mac, source_mac, TECLA_WIRE_V3_MAC_BYTES) == 0) return true;
    }
    return false;
}

static int binding_index(const tecla_wire_v3_gateway_dispatch_t *gateway,
                         uint32_t firmware_node_id,
                         const uint8_t source_mac[TECLA_WIRE_V3_MAC_BYTES])
{
    for (uint8_t i = 0U; i < gateway->binding_count; ++i) {
        const tecla_wire_v3_binding_t *binding = &gateway->bindings[i];
        if (binding->firmware_node_id == firmware_node_id &&
            memcmp(binding->mac, source_mac, TECLA_WIRE_V3_MAC_BYTES) == 0) return (int)i;
    }
    return -1;
}

static bool same_identity(const tecla_wire_v3_frame_view_t *a,
                          const tecla_wire_v3_frame_view_t *b)
{
    return a->header.firmware_node_id == b->header.firmware_node_id &&
           a->header.seq == b->header.seq &&
           memcmp(a->header.boot_id, b->header.boot_id, 16U) == 0;
}

static tecla_wire_v3_dispatch_status_t send_telemetry_ack(
    const tecla_wire_v3_frame_view_t *received,
    uint8_t scope,
    uint8_t reason,
    tecla_wire_v3_ack_send_fn send_ack,
    void *send_context,
    const uint8_t source_mac[TECLA_WIRE_V3_MAC_BYTES])
{
    tecla_wire_v3_header_t header = received->header;
    header.type = TECLA_WIRE_V3_TELEMETRY_ACK;
    tecla_wire_v3_message_t message = {0};
    message.telemetry_ack.scope = scope;
    message.telemetry_ack.reason = reason;
    uint8_t ack_frame[TECLA_WIRE_V3_MAX_FRAME_SIZE];
    size_t ack_len = 0U;
    if (tecla_wire_v3_encode_typed(&header, &message, ack_frame,
                                   sizeof(ack_frame), &ack_len) != TECLA_WIRE_V3_OK) {
        return TECLA_WIRE_V3_DISPATCH_MALFORMED;
    }
    return send_ack(send_context, source_mac, ack_frame, ack_len)
        ? TECLA_WIRE_V3_DISPATCH_ACCEPTED
        : TECLA_WIRE_V3_DISPATCH_ACK_TX_FAILED;
}

tecla_wire_v3_dispatch_status_t tecla_wire_v3_gateway_dispatch_init(
    tecla_wire_v3_gateway_dispatch_t *gateway,
    const tecla_wire_v3_binding_t *bindings,
    uint8_t binding_count)
{
    if (gateway == NULL || (binding_count != 0U && bindings == NULL))
        return TECLA_WIRE_V3_DISPATCH_INVALID_ARGUMENT;
    if (binding_count > TECLA_WIRE_V3_MAX_BINDINGS)
        return TECLA_WIRE_V3_DISPATCH_CONFIG_ERROR;
    for (uint8_t i = 0U; i < binding_count; ++i) {
        if (bindings[i].firmware_node_id == 0U || !mac_is_unicast(bindings[i].mac))
            return TECLA_WIRE_V3_DISPATCH_CONFIG_ERROR;
        for (uint8_t j = 0U; j < i; ++j) {
            if (bindings[i].firmware_node_id == bindings[j].firmware_node_id ||
                memcmp(bindings[i].mac, bindings[j].mac,
                       TECLA_WIRE_V3_MAC_BYTES) == 0) {
                return TECLA_WIRE_V3_DISPATCH_CONFIG_ERROR;
            }
        }
    }
    memset(gateway, 0, sizeof(*gateway));
    if (binding_count != 0U) memcpy(gateway->bindings, bindings, (size_t)binding_count * sizeof(bindings[0]));
    gateway->binding_count = binding_count;
    return TECLA_WIRE_V3_DISPATCH_ACCEPTED;
}

tecla_wire_v3_dispatch_status_t tecla_wire_v3_gateway_dispatch_set_bindings(
    tecla_wire_v3_gateway_dispatch_t *gateway,
    const tecla_wire_v3_binding_t *bindings,
    uint8_t binding_count)
{
    if (gateway == NULL || (binding_count != 0U && bindings == NULL))
        return TECLA_WIRE_V3_DISPATCH_INVALID_ARGUMENT;
    if (binding_count > TECLA_WIRE_V3_MAX_BINDINGS)
        return TECLA_WIRE_V3_DISPATCH_CONFIG_ERROR;
    for (uint8_t i = 0U; i < binding_count; ++i) {
        if (bindings[i].firmware_node_id == 0U || !mac_is_unicast(bindings[i].mac))
            return TECLA_WIRE_V3_DISPATCH_CONFIG_ERROR;
        for (uint8_t j = 0U; j < i; ++j) {
            if (bindings[i].firmware_node_id == bindings[j].firmware_node_id ||
                memcmp(bindings[i].mac, bindings[j].mac, TECLA_WIRE_V3_MAC_BYTES) == 0)
                return TECLA_WIRE_V3_DISPATCH_CONFIG_ERROR;
        }
    }
    memset(gateway->bindings, 0, sizeof(gateway->bindings));
    memset(gateway->management, 0, sizeof(gateway->management));
    memset(gateway->led_policies, 0, sizeof(gateway->led_policies));
    if (binding_count != 0U) memcpy(gateway->bindings, bindings, (size_t)binding_count * sizeof(bindings[0]));
    gateway->binding_count = binding_count;
    return TECLA_WIRE_V3_DISPATCH_ACCEPTED;
}

bool tecla_wire_v3_gateway_is_bound(
    const tecla_wire_v3_gateway_dispatch_t *gateway,
    uint32_t firmware_node_id,
    const uint8_t source_mac[TECLA_WIRE_V3_MAC_BYTES])
{
    return gateway != NULL && firmware_node_id != 0U && source_mac != NULL &&
        binding_matches(gateway, firmware_node_id, source_mac);
}

bool tecla_wire_v3_gateway_resolve_by_mac(
    const tecla_wire_v3_gateway_dispatch_t *gateway,
    const uint8_t source_mac[TECLA_WIRE_V3_MAC_BYTES],
    uint8_t *frame, size_t frame_len,
    uint32_t *bound_id_out, uint32_t *reported_id_out)
{
    if (bound_id_out != NULL) *bound_id_out = 0U;
    if (reported_id_out != NULL) *reported_id_out = 0U;
    if (gateway == NULL || source_mac == NULL || frame == NULL ||
        frame_len < TECLA_WIRE_V3_HEADER_SIZE) return false;
    const uint32_t reported = (uint32_t)frame[4] | ((uint32_t)frame[5] << 8) |
                              ((uint32_t)frame[6] << 16) | ((uint32_t)frame[7] << 24);
    if (reported_id_out != NULL) *reported_id_out = reported;
    for (uint8_t i = 0U; i < gateway->binding_count; ++i) {
        const tecla_wire_v3_binding_t *binding = &gateway->bindings[i];
        if (memcmp(binding->mac, source_mac, TECLA_WIRE_V3_MAC_BYTES) != 0) continue;
        if (bound_id_out != NULL) *bound_id_out = binding->firmware_node_id;
        if (reported != binding->firmware_node_id &&
            tecla_wire_v3_set_frame_node_id(frame, frame_len, binding->firmware_node_id) != TECLA_WIRE_V3_OK)
            return false;
        return true;
    }
    return false;
}

tecla_wire_v3_dispatch_status_t tecla_wire_v3_gateway_observe_capabilities(
    const tecla_wire_v3_gateway_dispatch_t *gateway,
    const uint8_t source_mac[TECLA_WIRE_V3_MAC_BYTES],
    const uint8_t *frame, size_t frame_len,
    tecla_wire_v3_header_t *header_out,
    tecla_wire_v3_capabilities_t *capabilities_out)
{
    if (gateway == NULL || source_mac == NULL || frame == NULL ||
        header_out == NULL || capabilities_out == NULL)
        return TECLA_WIRE_V3_DISPATCH_INVALID_ARGUMENT;
    tecla_wire_v3_header_t header;
    tecla_wire_v3_message_t message;
    if (tecla_wire_v3_decode_typed(frame, frame_len, &header, &message) != TECLA_WIRE_V3_OK)
        return TECLA_WIRE_V3_DISPATCH_MALFORMED;
    if (header.type != TECLA_WIRE_V3_CAPABILITIES)
        return TECLA_WIRE_V3_DISPATCH_NOT_CAPABILITIES;
    if (!binding_matches(gateway, header.firmware_node_id, source_mac))
        return TECLA_WIRE_V3_DISPATCH_UNAUTHORIZED;
    *header_out = header;
    *capabilities_out = message.capabilities;
    return TECLA_WIRE_V3_DISPATCH_ACCEPTED;
}

tecla_wire_v3_dispatch_status_t tecla_wire_v3_gateway_dispatch_management(
    tecla_wire_v3_gateway_dispatch_t *gateway,
    const uint8_t source_mac[TECLA_WIRE_V3_MAC_BYTES],
    const uint8_t *heartbeat_frame, size_t heartbeat_len,
    uint8_t decision_reason,
    uint32_t next_wake_interval_seconds,
    uint8_t *response_action_out,
    uint8_t *response_reason_out,
    tecla_wire_v3_ack_send_fn send_response,
    void *send_context)
{
    if (gateway == NULL || source_mac == NULL || heartbeat_frame == NULL ||
        response_action_out == NULL || response_reason_out == NULL ||
        send_response == NULL ||
        next_wake_interval_seconds < 30U ||
        next_wake_interval_seconds > 86400U ||
        (decision_reason != TECLA_WIRE_V3_REASON_NONE &&
         decision_reason != TECLA_WIRE_V3_REASON_SAMPLE_NOT_DUE &&
         decision_reason != TECLA_WIRE_V3_REASON_NODE_INACTIVE &&
         decision_reason != TECLA_WIRE_V3_REASON_NODE_MAINTENANCE &&
         decision_reason != TECLA_WIRE_V3_REASON_INVALID_NODE_MODE &&
         decision_reason != TECLA_WIRE_V3_REASON_NO_ENABLED_SENSORS &&
         decision_reason != TECLA_WIRE_V3_REASON_COMMAND_PENDING))
        return TECLA_WIRE_V3_DISPATCH_INVALID_ARGUMENT;
    tecla_wire_v3_header_t header;
    tecla_wire_v3_message_t message;
    if (tecla_wire_v3_decode_typed(heartbeat_frame, heartbeat_len,
            &header, &message) != TECLA_WIRE_V3_OK)
        return TECLA_WIRE_V3_DISPATCH_MALFORMED;
    if (header.type != TECLA_WIRE_V3_HEARTBEAT)
        return TECLA_WIRE_V3_DISPATCH_NOT_HEARTBEAT;
    const int index = binding_index(gateway, header.firmware_node_id, source_mac);
    if (index < 0) return TECLA_WIRE_V3_DISPATCH_UNAUTHORIZED;

    tecla_wire_v3_management_session_t *session = &gateway->management[index];
    if (session->valid && memcmp(session->boot_id, header.boot_id, 16U) == 0) {
        if (header.seq == session->wake_seq) {
            if (session->request_frame_len != heartbeat_len ||
                memcmp(session->request_frame, heartbeat_frame, heartbeat_len) != 0)
                return TECLA_WIRE_V3_DISPATCH_SEQUENCE_CONFLICT;
            *response_action_out = session->action;
            *response_reason_out = session->reason;
            return send_response(send_context, source_mac, session->response_frame,
                                 session->response_frame_len)
                ? TECLA_WIRE_V3_DISPATCH_DUPLICATE
                : TECLA_WIRE_V3_DISPATCH_ACK_TX_FAILED;
        }
        if (header.seq < session->wake_seq)
            return TECLA_WIRE_V3_DISPATCH_STALE_SEQUENCE;
    }

    uint8_t action = TECLA_WIRE_V3_SAMPLE_SKIP;
    uint8_t reason = decision_reason == TECLA_WIRE_V3_REASON_NONE
        ? TECLA_WIRE_V3_REASON_SAMPLE_NOT_DUE : decision_reason;
    if (message.heartbeat.effective_mode == 2U) {
        reason = TECLA_WIRE_V3_REASON_NODE_INACTIVE;
    } else if ((message.heartbeat.effective_mode == 1U ||
                message.heartbeat.effective_mode == 3U) &&
               decision_reason == TECLA_WIRE_V3_REASON_NONE) {
        action = TECLA_WIRE_V3_SAMPLE_REQUEST;
        reason = TECLA_WIRE_V3_REASON_NONE;
    } else if (message.heartbeat.effective_mode != 1U &&
               message.heartbeat.effective_mode != 3U) {
        reason = TECLA_WIRE_V3_REASON_INVALID_NODE_MODE;
    }

    tecla_wire_v3_header_t response_header = header;
    response_header.type = TECLA_WIRE_V3_MANAGEMENT_RESPONSE;
    tecla_wire_v3_message_t response_message = {0};
    response_message.management_response.action = action;
    response_message.management_response.reason = reason;
    response_message.management_response.next_wake_interval_s =
        next_wake_interval_seconds;
    if (message.heartbeat.led_supported) {
        response_message.management_response.led_policy_present = true;
        /* Maintenance and inactive never energize the test LED. */
        if (message.heartbeat.effective_mode == 1U)
            response_message.management_response.led_policy = gateway->led_policies[index];
    }
    tecla_wire_v3_management_session_t next = {0};
    next.valid = true;
    memcpy(next.boot_id, header.boot_id, sizeof(next.boot_id));
    next.wake_seq = header.seq;
    next.action = action;
    next.reason = reason;
    if (heartbeat_len > sizeof(next.request_frame))
        return TECLA_WIRE_V3_DISPATCH_MALFORMED;
    memcpy(next.request_frame, heartbeat_frame, heartbeat_len);
    next.request_frame_len = (uint16_t)heartbeat_len;
    size_t response_frame_len = 0U;
    if (tecla_wire_v3_encode_typed(&response_header, &response_message,
            next.response_frame, sizeof(next.response_frame),
            &response_frame_len) != TECLA_WIRE_V3_OK ||
        response_frame_len > UINT16_MAX) {
        return TECLA_WIRE_V3_DISPATCH_MALFORMED;
    }
    next.response_frame_len = (uint16_t)response_frame_len;
    gateway->management[index] = next;
    *response_action_out = next.action;
    *response_reason_out = next.reason;
    return send_response(send_context, source_mac, next.response_frame,
                         next.response_frame_len)
        ? TECLA_WIRE_V3_DISPATCH_ACCEPTED
        : TECLA_WIRE_V3_DISPATCH_ACK_TX_FAILED;
}

tecla_wire_v3_dispatch_status_t tecla_wire_v3_gateway_accept_management_ack(
    tecla_wire_v3_gateway_dispatch_t *gateway,
    const uint8_t source_mac[TECLA_WIRE_V3_MAC_BYTES],
    const uint8_t *ack_frame, size_t ack_len,
    tecla_wire_v3_header_t *header_out,
    tecla_wire_v3_management_ack_t *ack_out)
{
    if (gateway == NULL || source_mac == NULL || ack_frame == NULL ||
        header_out == NULL || ack_out == NULL)
        return TECLA_WIRE_V3_DISPATCH_INVALID_ARGUMENT;
    tecla_wire_v3_header_t header;
    tecla_wire_v3_message_t message;
    if (tecla_wire_v3_decode_typed(ack_frame, ack_len, &header, &message) != TECLA_WIRE_V3_OK)
        return TECLA_WIRE_V3_DISPATCH_MALFORMED;
    if (header.type != TECLA_WIRE_V3_MANAGEMENT_ACK)
        return TECLA_WIRE_V3_DISPATCH_NOT_MANAGEMENT_ACK;
    const int index = binding_index(gateway, header.firmware_node_id, source_mac);
    if (index < 0) return TECLA_WIRE_V3_DISPATCH_UNAUTHORIZED;
    tecla_wire_v3_management_session_t *session = &gateway->management[index];
    if (!session->valid || session->wake_seq != header.seq ||
        memcmp(session->boot_id, header.boot_id, sizeof(session->boot_id)) != 0 ||
        session->action != message.management_ack.action)
        return TECLA_WIRE_V3_DISPATCH_ACK_MISMATCH;
    if (session->ack_stage != 0U &&
        (session->ack_stage != message.management_ack.stage ||
         session->ack_reason != message.management_ack.reason))
        return TECLA_WIRE_V3_DISPATCH_ACK_MISMATCH;
    session->ack_stage = message.management_ack.stage;
    session->ack_reason = message.management_ack.reason;
    *header_out = header;
    *ack_out = message.management_ack;
    return TECLA_WIRE_V3_DISPATCH_ACCEPTED;
}

tecla_wire_v3_dispatch_status_t tecla_wire_v3_gateway_dispatch_frame(
    tecla_wire_v3_gateway_dispatch_t *gateway,
    const uint8_t source_mac[TECLA_WIRE_V3_MAC_BYTES],
    const uint8_t *frame,
    size_t frame_len,
    tecla_wire_v3_ack_send_fn send_ack,
    void *send_context)
{
    if (gateway == NULL || source_mac == NULL || frame == NULL || send_ack == NULL)
        return TECLA_WIRE_V3_DISPATCH_INVALID_ARGUMENT;
    tecla_wire_v3_frame_view_t received;
    if (tecla_wire_v3_decode(frame, frame_len, &received) != TECLA_WIRE_V3_OK) {
        gateway->malformed_count++;
        return TECLA_WIRE_V3_DISPATCH_MALFORMED;
    }
    if (received.header.type != TECLA_WIRE_V3_TELEMETRY)
        return TECLA_WIRE_V3_DISPATCH_NOT_TELEMETRY;
    if (!binding_matches(gateway, received.header.firmware_node_id, source_mac)) {
        gateway->dropped_untrusted++;
        return TECLA_WIRE_V3_DISPATCH_UNAUTHORIZED;
    }

    for (uint8_t i = 0U; i < gateway->queue_count; ++i) {
        tecla_wire_v3_frame_view_t prior;
        const tecla_wire_v3_buffered_telemetry_t *record = &gateway->queue[i];
        if (tecla_wire_v3_decode(record->frame, record->frame_len, &prior) != TECLA_WIRE_V3_OK)
            continue;
        if (!same_identity(&received, &prior)) continue;
        if (record->frame_len != frame_len || memcmp(record->frame, frame, frame_len) != 0) {
            gateway->conflicting_duplicate_count++;
            return TECLA_WIRE_V3_DISPATCH_SEQUENCE_CONFLICT;
        }
        const tecla_wire_v3_dispatch_status_t ack = send_telemetry_ack(
            &received, 1U, 0U, send_ack, send_context, source_mac);
        return ack == TECLA_WIRE_V3_DISPATCH_ACCEPTED
            ? TECLA_WIRE_V3_DISPATCH_DUPLICATE : ack;
    }

    if (gateway->queue_count >= TECLA_WIRE_V3_VOLATILE_QUEUE_CAPACITY) {
        gateway->overflow_count++;
        const uint8_t evict_index = gateway->queue_head_in_flight ? 1U : 0U;
        const size_t following_count = (size_t)gateway->queue_count - evict_index - 1U;
        memmove(&gateway->queue[evict_index], &gateway->queue[evict_index + 1U],
                following_count * sizeof(gateway->queue[0]));
        gateway->queue_count--;
    }

    tecla_wire_v3_buffered_telemetry_t *stored = &gateway->queue[gateway->queue_count];
    memcpy(stored->source_mac, source_mac, TECLA_WIRE_V3_MAC_BYTES);
    memcpy(stored->frame, frame, frame_len);
    stored->frame_len = frame_len;
    gateway->queue_count++;
    return send_telemetry_ack(&received, 1U, 0U, send_ack, send_context,
                              source_mac);
}

tecla_wire_v3_dispatch_status_t tecla_wire_v3_gateway_queue_snapshot(
    const tecla_wire_v3_gateway_dispatch_t *gateway,
    tecla_wire_v3_buffered_telemetry_t *out,
    uint8_t out_capacity,
    uint8_t *count_out)
{
    if (gateway == NULL || count_out == NULL || (out == NULL && out_capacity != 0U))
        return TECLA_WIRE_V3_DISPATCH_INVALID_ARGUMENT;
    *count_out = gateway->queue_count;
    if (out_capacity < gateway->queue_count)
        return TECLA_WIRE_V3_DISPATCH_CONFIG_ERROR;
    if (gateway->queue_count != 0U) {
        memcpy(out, gateway->queue,
               (size_t)gateway->queue_count * sizeof(gateway->queue[0]));
    }
    return TECLA_WIRE_V3_DISPATCH_ACCEPTED;
}

tecla_wire_v3_dispatch_status_t tecla_wire_v3_gateway_queue_peek_head(
    const tecla_wire_v3_gateway_dispatch_t *gateway,
    tecla_wire_v3_buffered_telemetry_t *out)
{
    if (gateway == NULL || out == NULL) return TECLA_WIRE_V3_DISPATCH_INVALID_ARGUMENT;
    if (gateway->queue_count == 0U) return TECLA_WIRE_V3_DISPATCH_QUEUE_EMPTY;
    *out = gateway->queue[0];
    return TECLA_WIRE_V3_DISPATCH_ACCEPTED;
}

tecla_wire_v3_dispatch_status_t tecla_wire_v3_gateway_queue_ack_head(
    tecla_wire_v3_gateway_dispatch_t *gateway,
    uint32_t firmware_node_id,
    const uint8_t boot_id[16],
    uint32_t seq)
{
    if (gateway == NULL || boot_id == NULL || firmware_node_id == 0U || seq == 0U)
        return TECLA_WIRE_V3_DISPATCH_INVALID_ARGUMENT;
    if (gateway->queue_count == 0U) return TECLA_WIRE_V3_DISPATCH_QUEUE_EMPTY;
    tecla_wire_v3_frame_view_t head;
    const tecla_wire_v3_buffered_telemetry_t *record = &gateway->queue[0];
    if (tecla_wire_v3_decode(record->frame, record->frame_len, &head) != TECLA_WIRE_V3_OK ||
        head.header.firmware_node_id != firmware_node_id || head.header.seq != seq ||
        memcmp(head.header.boot_id, boot_id, 16U) != 0) {
        return TECLA_WIRE_V3_DISPATCH_HEAD_MISMATCH;
    }
    if (gateway->queue_count > 1U) {
        memmove(&gateway->queue[0], &gateway->queue[1],
                (size_t)(gateway->queue_count - 1U) * sizeof(gateway->queue[0]));
    }
    gateway->queue_count--;
    memset(&gateway->queue[gateway->queue_count], 0, sizeof(gateway->queue[0]));
    gateway->queue_head_in_flight = false;
    return TECLA_WIRE_V3_DISPATCH_ACCEPTED;
}

tecla_wire_v3_dispatch_status_t tecla_wire_v3_gateway_queue_set_head_in_flight(
    tecla_wire_v3_gateway_dispatch_t *gateway,
    uint32_t firmware_node_id,
    const uint8_t boot_id[16],
    uint32_t seq,
    bool in_flight)
{
    if (gateway == NULL || boot_id == NULL || firmware_node_id == 0U || seq == 0U)
        return TECLA_WIRE_V3_DISPATCH_INVALID_ARGUMENT;
    if (gateway->queue_count == 0U) return TECLA_WIRE_V3_DISPATCH_QUEUE_EMPTY;
    tecla_wire_v3_frame_view_t head;
    const tecla_wire_v3_buffered_telemetry_t *record = &gateway->queue[0];
    if (tecla_wire_v3_decode(record->frame, record->frame_len, &head) != TECLA_WIRE_V3_OK ||
        head.header.firmware_node_id != firmware_node_id || head.header.seq != seq ||
        memcmp(head.header.boot_id, boot_id, sizeof(head.header.boot_id)) != 0)
        return TECLA_WIRE_V3_DISPATCH_HEAD_MISMATCH;
    gateway->queue_head_in_flight = in_flight;
    return TECLA_WIRE_V3_DISPATCH_ACCEPTED;
}
