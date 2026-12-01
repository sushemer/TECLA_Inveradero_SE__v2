#ifndef TECLA_GATEWAY_COMMAND_WIRE_BRIDGE_H
#define TECLA_GATEWAY_COMMAND_WIRE_BRIDGE_H

#include <stdbool.h>
#include <stddef.h>

#include "command_queue.h"
#include "tecla_wire_v3.h"

/* Converts a decoded v3 application ACK only when it matches the persisted
 * command identity and revision envelope. It does not mutate the queue. */
bool tecla_gateway_command_wire_ack_to_queue(
    const tecla_gateway_command_t *command,
    const tecla_wire_v3_header_t *header,
    const tecla_wire_v3_command_ack_t *wire_ack,
    tecla_gateway_command_ack_t *queue_ack_out);

/* Store only the exact serialized v3 command payload in the NVS FIFO. The
 * frame header is rebuilt at dispatch with the currently awake node session. */
bool tecla_gateway_command_wire_config_to_queue(
    const tecla_wire_v3_command_config_t *wire_config,
    tecla_gateway_command_t *queue_command_in_out);

/* Rebuild and validate a COMMAND_CONFIG frame for one current node session. */
bool tecla_gateway_command_wire_config_frame(
    const tecla_gateway_command_t *queue_command,
    const uint8_t node_boot_id[16],
    uint32_t dispatch_seq,
    uint8_t *frame_out,
    size_t frame_capacity,
    size_t *frame_length_out);

#endif
