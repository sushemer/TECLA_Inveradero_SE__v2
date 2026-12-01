#ifndef TECLA_GATEWAY_COMMAND_WIRE_BRIDGE_H
#define TECLA_GATEWAY_COMMAND_WIRE_BRIDGE_H

#include <stdbool.h>

#include "command_queue.h"
#include "tecla_wire_v3.h"

/* Converts a decoded v3 application ACK only when it matches the persisted
 * command identity and revision envelope. It does not mutate the queue. */
bool tecla_gateway_command_wire_ack_to_queue(
    const tecla_gateway_command_t *command,
    const tecla_wire_v3_header_t *header,
    const tecla_wire_v3_command_ack_t *wire_ack,
    tecla_gateway_command_ack_t *queue_ack_out);

#endif
