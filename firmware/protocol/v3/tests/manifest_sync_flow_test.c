#include "../tecla_wire_v3.h"
#include "../gateway_dispatch.h"
#include "../../../gateway/src/telemetria/constructor_configuracion_manifiesto.h"
#include "../../../nodo/src/configuracion/manifest_config_state.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    uint8_t destination[6];
    uint8_t frame[TECLA_WIRE_V3_MAX_FRAME_SIZE];
    size_t frame_len;
} response_capture_t;

static bool capture_response(void *context, const uint8_t destination_mac[6],
    const uint8_t *frame, size_t frame_len)
{
    response_capture_t *capture = context;
    if (capture == NULL || destination_mac == NULL || frame == NULL ||
        frame_len > sizeof(capture->frame)) return false;
    memcpy(capture->destination, destination_mac, sizeof(capture->destination));
    memcpy(capture->frame, frame, frame_len);
    capture->frame_len = frame_len;
    return true;
}

static void fill_boot_id(uint8_t boot_id[16])
{
    for (uint8_t i = 0U; i < 16U; ++i) boot_id[i] = (uint8_t)(0x30U + i);
    boot_id[6] = (uint8_t)((boot_id[6] & 0x0FU) | 0x40U);
    boot_id[8] = (uint8_t)((boot_id[8] & 0x3FU) | 0x80U);
}

static size_t encode(const tecla_wire_v3_header_t *header,
                     const tecla_wire_v3_message_t *message,
                     uint8_t frame[TECLA_WIRE_V3_MAX_FRAME_SIZE])
{
    size_t length = 0U;
    assert(tecla_wire_v3_encode_typed(header, message, frame,
        TECLA_WIRE_V3_MAX_FRAME_SIZE, &length) == TECLA_WIRE_V3_OK);
    return length;
}

int main(void)
{
    const uint8_t mac[6] = {0x02U,0x10U,0x20U,0x30U,0x40U,0x50U};
    uint8_t manifest_hash[32];
    uint8_t assignment_hash[32];
    memset(manifest_hash, 0xA5, sizeof(manifest_hash));
    memset(assignment_hash, 0x5A, sizeof(assignment_hash));

    tecla_gateway_manifest_node_view_t node = {0};
    node.administrative_state = TECLA_GATEWAY_ADMIN_OPERATIONAL;
    node.sample_interval_seconds = 31U;
    node.management_poll_interval_seconds = 600U;
    node.slot_count = 2U;
    node.slots[0] = (tecla_gateway_manifest_slot_view_t){1U,
        TECLA_GATEWAY_ADMIN_OPERATIONAL};
    node.slots[1] = (tecla_gateway_manifest_slot_view_t){2U,
        TECLA_GATEWAY_ADMIN_OPERATIONAL};
    tecla_wire_v3_manifest_config_t expected = {0};
    assert(tecla_gateway_manifest_config_build(&node, manifest_hash,
        assignment_hash, &expected) == TECLA_GATEWAY_MANIFEST_CONFIG_OK);
    assert(expected.sample_interval_s == 31U);
    node.sample_interval_seconds = 29U;
    tecla_wire_v3_manifest_config_t invalid_interval_config = {0};
    assert(tecla_gateway_manifest_config_build(&node, manifest_hash,
        assignment_hash, &invalid_interval_config) ==
        TECLA_GATEWAY_MANIFEST_CONFIG_INVALID_INTERVAL);
    node.sample_interval_seconds = 31U;

    const tecla_wire_v3_binding_t binding = {.firmware_node_id=70001U,
        .mac={0x02U,0x10U,0x20U,0x30U,0x40U,0x50U}};
    tecla_wire_v3_gateway_dispatch_t gateway_dispatch = {0};
    assert(tecla_wire_v3_gateway_dispatch_init(&gateway_dispatch, &binding, 1U) ==
        TECLA_WIRE_V3_DISPATCH_ACCEPTED);
    assert(tecla_wire_v3_gateway_is_bound(&gateway_dispatch, 70001U, mac));
    assert(!tecla_wire_v3_gateway_is_bound(&gateway_dispatch, 70001U,
        (const uint8_t[]){0x02U,0x10U,0x20U,0x30U,0x40U,0x51U}));
    assert(!tecla_wire_v3_gateway_is_bound(&gateway_dispatch, 70002U, mac));

    tecla_wire_v3_capabilities_t capabilities = {0};
    capabilities.slot_count = 2U;
    capabilities.slots[0] = (tecla_wire_v3_capability_t){.slot_code=1U,
        .measurement_count=2U,.measurement_codes={1U,2U}};
    capabilities.slots[1] = (tecla_wire_v3_capability_t){.slot_code=2U,
        .measurement_count=1U,.measurement_codes={7U}};

    tecla_wire_v3_header_t header = {.firmware_node_id=70001U,.seq=9U,
        .type=TECLA_WIRE_V3_HEARTBEAT};
    fill_boot_id(header.boot_id);
    tecla_wire_v3_message_t message = {0};
    message.heartbeat.effective_mode = 1U;
    message.heartbeat.battery_millivolts = UINT16_MAX;
    message.heartbeat.battery_percent = UINT8_MAX;
    uint8_t frame[TECLA_WIRE_V3_MAX_FRAME_SIZE];
    size_t frame_len = encode(&header, &message, frame);
    tecla_wire_v3_header_t decoded_header;
    tecla_wire_v3_message_t decoded_message;
    assert(tecla_wire_v3_decode_typed(frame, frame_len, &decoded_header,
        &decoded_message) == TECLA_WIRE_V3_OK);
    assert(memcmp(decoded_message.heartbeat.manifest_revision_applied,
        manifest_hash, 32U) != 0);

    header.type = TECLA_WIRE_V3_MANIFEST_CONFIG;
    memset(&message, 0, sizeof(message));
    message.manifest_config = expected;
    frame_len = encode(&header, &message, frame);
    assert(tecla_wire_v3_decode_typed(frame, frame_len, &decoded_header,
        &decoded_message) == TECLA_WIRE_V3_OK);
    assert(decoded_header.firmware_node_id == 70001U && decoded_header.seq == 9U &&
           memcmp(decoded_header.boot_id, header.boot_id, 16U) == 0);
    assert(tecla_node_manifest_validate(&decoded_message.manifest_config,
        &capabilities) == TECLA_NODE_MANIFEST_OK);

    uint8_t persisted[TECLA_NODE_MANIFEST_RECORD_SIZE];
    tecla_wire_v3_manifest_config_t restored = {0};
    assert(tecla_node_manifest_encode_record(&decoded_message.manifest_config,
        &capabilities, 70001U, persisted) == TECLA_NODE_MANIFEST_OK);
    assert(tecla_node_manifest_decode_record(persisted, sizeof(persisted),
        70001U, &capabilities, &restored) == TECLA_NODE_MANIFEST_OK);
    tecla_configuracion_nodo_t runtime = {0};
    assert(tecla_node_manifest_apply_runtime(&restored, &capabilities,
        &runtime) == TECLA_NODE_MANIFEST_OK);
    assert(runtime.estado_operativo == TECLA_NODO_OPERATIVO &&
           runtime.intervalo_lectura_s == 31U && runtime.mascara_sensores_habilitados != 0U);

    header.type = TECLA_WIRE_V3_MANIFEST_ACK;
    memset(&message, 0, sizeof(message));
    memcpy(message.manifest_ack.manifest_revision, restored.manifest_revision, 32U);
    memcpy(message.manifest_ack.assignment_revision, restored.assignment_revision, 32U);
    message.manifest_ack.stage = 1U;
    frame_len = encode(&header, &message, frame);
    assert(tecla_wire_v3_decode_typed(frame, frame_len, &decoded_header,
        &decoded_message) == TECLA_WIRE_V3_OK);
    assert(decoded_message.manifest_ack.stage == 1U &&
           memcmp(decoded_message.manifest_ack.manifest_revision,
                  expected.manifest_revision, 32U) == 0 &&
           memcmp(decoded_message.manifest_ack.assignment_revision,
                  expected.assignment_revision, 32U) == 0);

    header.type = TECLA_WIRE_V3_HEARTBEAT;
    memset(&message, 0, sizeof(message));
    message.heartbeat.effective_mode = 1U;
    message.heartbeat.battery_millivolts = UINT16_MAX;
    message.heartbeat.battery_percent = UINT8_MAX;
    memcpy(message.heartbeat.manifest_revision_applied,
        restored.manifest_revision, 32U);
    memcpy(message.heartbeat.assignment_revision_applied,
        restored.assignment_revision, 32U);
    frame_len = encode(&header, &message, frame);
    assert(tecla_wire_v3_decode_typed(frame, frame_len, &decoded_header,
        &decoded_message) == TECLA_WIRE_V3_OK);
    assert(memcmp(decoded_message.heartbeat.manifest_revision_applied,
        expected.manifest_revision, 32U) == 0 &&
        memcmp(decoded_message.heartbeat.assignment_revision_applied,
        expected.assignment_revision, 32U) == 0);

    header.type = TECLA_WIRE_V3_MANAGEMENT_RESPONSE;
    memset(&message, 0, sizeof(message));
    message.management_response.action = TECLA_WIRE_V3_SAMPLE_REQUEST;
    message.management_response.reason = TECLA_WIRE_V3_REASON_NONE;
    message.management_response.next_wake_interval_s = 600U;
    frame_len = encode(&header, &message, frame);
    assert(tecla_wire_v3_decode_typed(frame, frame_len, &decoded_header,
        &decoded_message) == TECLA_WIRE_V3_OK);
    assert(runtime.estado_operativo == TECLA_NODO_OPERATIVO &&
           decoded_message.management_response.action == TECLA_WIRE_V3_SAMPLE_REQUEST);

    header.type = TECLA_WIRE_V3_MANAGEMENT_ACK;
    memset(&message, 0, sizeof(message));
    message.management_ack.action = TECLA_WIRE_V3_SAMPLE_REQUEST;
    message.management_ack.stage = TECLA_WIRE_V3_MANAGEMENT_ACK_RECEIVED;
    frame_len = encode(&header, &message, frame);
    assert(tecla_wire_v3_decode_typed(frame, frame_len, &decoded_header,
        &decoded_message) == TECLA_WIRE_V3_OK);
    assert(decoded_message.management_ack.stage == TECLA_WIRE_V3_MANAGEMENT_ACK_RECEIVED);

    node.slot_count = 0U;
    tecla_wire_v3_manifest_config_t no_sensor_config = {0};
    assert(tecla_gateway_manifest_config_build(&node, manifest_hash,
        assignment_hash, &no_sensor_config) == TECLA_GATEWAY_MANIFEST_CONFIG_OK);
    assert(!tecla_gateway_manifest_config_has_enabled_slots(&no_sensor_config));
    header.type = TECLA_WIRE_V3_HEARTBEAT;
    header.seq = 10U;
    memset(&message, 0, sizeof(message));
    message.heartbeat.effective_mode = 1U;
    message.heartbeat.battery_millivolts = UINT16_MAX;
    message.heartbeat.battery_percent = UINT8_MAX;
    frame_len = encode(&header, &message, frame);
    response_capture_t response_capture = {0};
    uint8_t response_action = 0U;
    uint8_t response_reason = 0U;
    assert(tecla_wire_v3_gateway_dispatch_management(&gateway_dispatch, mac,
        frame, frame_len, TECLA_WIRE_V3_REASON_NO_ENABLED_SENSORS, 600U,
        &response_action, &response_reason, capture_response,
        &response_capture) == TECLA_WIRE_V3_DISPATCH_ACCEPTED);
    assert(response_action == TECLA_WIRE_V3_SAMPLE_SKIP &&
           response_reason == TECLA_WIRE_V3_REASON_NO_ENABLED_SENSORS &&
           response_capture.frame_len != 0U);
    assert(tecla_wire_v3_decode_typed(response_capture.frame,
        response_capture.frame_len, &decoded_header, &decoded_message) ==
        TECLA_WIRE_V3_OK);
    assert(decoded_message.management_response.action == TECLA_WIRE_V3_SAMPLE_SKIP &&
           decoded_message.management_response.reason ==
               TECLA_WIRE_V3_REASON_NO_ENABLED_SENSORS);
    (void)mac;
    puts("PASS manifest_sync_hash_persist_ack_then_management_request");
    return 0;
}
