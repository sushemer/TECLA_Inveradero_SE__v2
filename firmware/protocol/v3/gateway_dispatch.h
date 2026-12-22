#ifndef TECLA_WIRE_V3_GATEWAY_DISPATCH_H
#define TECLA_WIRE_V3_GATEWAY_DISPATCH_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "tecla_wire_v3.h"

#define TECLA_WIRE_V3_MAC_BYTES 6U
#define TECLA_WIRE_V3_MAX_BINDINGS 10U
/* 64 complete frames leave headroom for the first five readings from ten
 * nodes while central ingestion is absent. This remains bounded, volatile
 * RAM and is not a durable/offline delivery queue. When full, the oldest
 * telemetry is evicted and overflow_count records the loss. */
#define TECLA_WIRE_V3_VOLATILE_QUEUE_CAPACITY 64U

typedef struct {
    uint32_t firmware_node_id;
    uint8_t mac[TECLA_WIRE_V3_MAC_BYTES];
} tecla_wire_v3_binding_t;

typedef struct {
    uint8_t source_mac[TECLA_WIRE_V3_MAC_BYTES];
    size_t frame_len;
    uint8_t frame[TECLA_WIRE_V3_MAX_FRAME_SIZE];
} tecla_wire_v3_buffered_telemetry_t;

typedef struct {
    bool valid;
    uint8_t boot_id[16];
    uint32_t wake_seq;
    uint8_t action;
    uint8_t reason;
    uint16_t request_frame_len;
    uint8_t request_frame[TECLA_WIRE_V3_MAX_FRAME_SIZE];
    uint16_t response_frame_len;
    uint8_t response_frame[TECLA_WIRE_V3_MAX_FRAME_SIZE];
    uint8_t ack_stage;
    uint8_t ack_reason;
} tecla_wire_v3_management_session_t;

typedef enum {
    TECLA_WIRE_V3_DISPATCH_ACCEPTED = 0,
    TECLA_WIRE_V3_DISPATCH_DUPLICATE,
    TECLA_WIRE_V3_DISPATCH_UNAUTHORIZED,
    TECLA_WIRE_V3_DISPATCH_NOT_TELEMETRY,
    TECLA_WIRE_V3_DISPATCH_MALFORMED,
    TECLA_WIRE_V3_DISPATCH_SEQUENCE_CONFLICT,
    TECLA_WIRE_V3_DISPATCH_CACHE_FULL,
    TECLA_WIRE_V3_DISPATCH_ACK_TX_FAILED,
    TECLA_WIRE_V3_DISPATCH_INVALID_ARGUMENT,
    TECLA_WIRE_V3_DISPATCH_CONFIG_ERROR,
    TECLA_WIRE_V3_DISPATCH_QUEUE_EMPTY,
    TECLA_WIRE_V3_DISPATCH_HEAD_MISMATCH,
    TECLA_WIRE_V3_DISPATCH_NOT_HEARTBEAT,
    TECLA_WIRE_V3_DISPATCH_NOT_MANAGEMENT_ACK,
    TECLA_WIRE_V3_DISPATCH_STALE_SEQUENCE,
    TECLA_WIRE_V3_DISPATCH_ACK_MISMATCH,
    TECLA_WIRE_V3_DISPATCH_NOT_CAPABILITIES
} tecla_wire_v3_dispatch_status_t;

typedef bool (*tecla_wire_v3_ack_send_fn)(void *context,
                                          const uint8_t destination_mac[6],
                                          const uint8_t *frame,
                                          size_t frame_len);

typedef struct {
    tecla_wire_v3_binding_t bindings[TECLA_WIRE_V3_MAX_BINDINGS];
    uint8_t binding_count;
    tecla_wire_v3_buffered_telemetry_t queue[TECLA_WIRE_V3_VOLATILE_QUEUE_CAPACITY];
    uint8_t queue_count;
    /* Protects the head while the gateway waits for the central API. If the
     * queue fills during that request, evict the oldest non-in-flight frame. */
    bool queue_head_in_flight;
    tecla_wire_v3_management_session_t management[TECLA_WIRE_V3_MAX_BINDINGS];
    /* RAM only, refreshed with the active server manifest. */
    tecla_wire_v3_led_policy_t led_policies[TECLA_WIRE_V3_MAX_BINDINGS];
    uint32_t dropped_untrusted;
    uint32_t malformed_count;
    uint32_t overflow_count;
    uint32_t conflicting_duplicate_count;
} tecla_wire_v3_gateway_dispatch_t;

/* Binding is an explicit routing allowlist only; a MAC is not authentication.
 * No binding is inferred from profile, RSSI, SQL ID, or broadcast. */
tecla_wire_v3_dispatch_status_t tecla_wire_v3_gateway_dispatch_init(
    tecla_wire_v3_gateway_dispatch_t *gateway,
    const tecla_wire_v3_binding_t *bindings,
    uint8_t binding_count);

/* Replace the radio allowlist after validating a fresh server manifest.
 * The buffered telemetry queue and counters are preserved. Caller must
 * serialize this operation against dispatch_frame(). */
tecla_wire_v3_dispatch_status_t tecla_wire_v3_gateway_dispatch_set_bindings(
    tecla_wire_v3_gateway_dispatch_t *gateway,
    const tecla_wire_v3_binding_t *bindings,
    uint8_t binding_count);

/* Read-only exact ID+MAC allowlist check. Callers must serialize this against
 * set_bindings() when the binding table can change at runtime. */
bool tecla_wire_v3_gateway_is_bound(
    const tecla_wire_v3_gateway_dispatch_t *gateway,
    uint32_t firmware_node_id,
    const uint8_t source_mac[TECLA_WIRE_V3_MAC_BYTES]);

/* Buffers complete frames in bounded volatile RAM before sending
 * LOCAL_VOLATILE_BUFFERED. When full, the oldest pending frame is evicted and
 * overflow_count increases so the newest frame can be retained. ACK callback
 * only reports that the radio adapter accepted the send request; the node still
 * must receive and validate the application ACK. No central commit is implied. */
/* Identity by MAC. The radio MAC is the board's identity; the ID inside the
 * frame is only what the board has cached. If source_mac is bound, the frame's
 * ID is replaced by the bound ID so every later step (allowlist, queue, API)
 * keeps working by ID. Returns false when the MAC is not bound; the frame is
 * left untouched. Callers must serialize this against set_bindings(). */
bool tecla_wire_v3_gateway_resolve_by_mac(
    const tecla_wire_v3_gateway_dispatch_t *gateway,
    const uint8_t source_mac[TECLA_WIRE_V3_MAC_BYTES],
    uint8_t *frame, size_t frame_len,
    uint32_t *bound_id_out, uint32_t *reported_id_out);

tecla_wire_v3_dispatch_status_t tecla_wire_v3_gateway_dispatch_frame(
    tecla_wire_v3_gateway_dispatch_t *gateway,
    const uint8_t source_mac[TECLA_WIRE_V3_MAC_BYTES],
    const uint8_t *frame,
    size_t frame_len,
    tecla_wire_v3_ack_send_fn send_ack,
    void *send_context);

/* Validate the node's self-reported compiled capabilities against the active
 * ID+MAC binding. This is an inventory report, not proof of physical wiring. */
tecla_wire_v3_dispatch_status_t tecla_wire_v3_gateway_observe_capabilities(
    const tecla_wire_v3_gateway_dispatch_t *gateway,
    const uint8_t source_mac[TECLA_WIRE_V3_MAC_BYTES],
    const uint8_t *frame, size_t frame_len,
    tecla_wire_v3_header_t *header_out,
    tecla_wire_v3_capabilities_t *capabilities_out);

/* A HEARTBEAT is the node saying it is awake and listening. This responds
 * unicast to that registered MAC and replays the exact response for an exact
 * duplicate heartbeat. `decision_reason` is the gateway's local sampling
 * decision: NONE requests a sample; any allowed skip reason tells the node
 * why no sample is requested. Node-reported mode has priority for maintenance
 * and inactive states. */
tecla_wire_v3_dispatch_status_t tecla_wire_v3_gateway_dispatch_management(
    tecla_wire_v3_gateway_dispatch_t *gateway,
    const uint8_t source_mac[TECLA_WIRE_V3_MAC_BYTES],
    const uint8_t *heartbeat_frame, size_t heartbeat_len,
    uint8_t decision_reason,
    uint32_t next_wake_interval_seconds,
    uint8_t *response_action_out,
    uint8_t *response_reason_out,
    tecla_wire_v3_ack_send_fn send_response,
    void *send_context);

/* Accept only a node application ACK correlated to the latest response for
 * the same registered ID, MAC, boot_id, wake seq, and action. */
tecla_wire_v3_dispatch_status_t tecla_wire_v3_gateway_accept_management_ack(
    tecla_wire_v3_gateway_dispatch_t *gateway,
    const uint8_t source_mac[TECLA_WIRE_V3_MAC_BYTES],
    const uint8_t *ack_frame, size_t ack_len,
    tecla_wire_v3_header_t *header_out,
    tecla_wire_v3_management_ack_t *ack_out);

/* Read-only queue snapshot for a future local UI/consumer. */
tecla_wire_v3_dispatch_status_t tecla_wire_v3_gateway_queue_snapshot(
    const tecla_wire_v3_gateway_dispatch_t *gateway,
    tecla_wire_v3_buffered_telemetry_t *out,
    uint8_t out_capacity,
    uint8_t *count_out);

tecla_wire_v3_dispatch_status_t tecla_wire_v3_gateway_queue_peek_head(
    const tecla_wire_v3_gateway_dispatch_t *gateway,
    tecla_wire_v3_buffered_telemetry_t *out);

/* Call only after the downstream consumer has durably handled the head item.
 * Identity matching prevents releasing a different or not-yet-consumed frame. */
tecla_wire_v3_dispatch_status_t tecla_wire_v3_gateway_queue_ack_head(
    tecla_wire_v3_gateway_dispatch_t *gateway,
    uint32_t firmware_node_id,
    const uint8_t boot_id[16],
    uint32_t seq);

/* Mark the exact queue head as being posted to the central API, or release
 * that protection after a failed request. Both calls validate the head key. */
tecla_wire_v3_dispatch_status_t tecla_wire_v3_gateway_queue_set_head_in_flight(
    tecla_wire_v3_gateway_dispatch_t *gateway,
    uint32_t firmware_node_id,
    const uint8_t boot_id[16],
    uint32_t seq,
    bool in_flight);

#endif
