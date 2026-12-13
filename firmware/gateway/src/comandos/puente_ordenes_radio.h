#ifndef TECLA_GATEWAY_COMMAND_WIRE_BRIDGE_H
#define TECLA_GATEWAY_COMMAND_WIRE_BRIDGE_H

#include <stdbool.h>
#include <stddef.h>

#include "cola_comandos.h"
#include "tecla_wire_v3.h"

// Convierte un ACK de aplicación solo si coincide con la identidad y revisión
// persistidas de la orden. Esta función no modifica la cola.
bool tecla_gateway_command_wire_ack_to_queue(
    const tecla_gateway_command_t *command,
    const tecla_wire_v3_header_t *header,
    const tecla_wire_v3_command_ack_t *wire_ack,
    tecla_gateway_command_ack_t *queue_ack_out);

// Guarda en la FIFO NVS solo el contenido serializado de la orden. Al enviarla,
// reconstruye el encabezado con la sesión actual del nodo despierto.
bool tecla_gateway_command_wire_config_to_queue(
    const tecla_wire_v3_command_config_t *wire_config,
    tecla_gateway_command_t *queue_command_in_out);

// Reconstruye y valida una trama de configuración para la sesión actual del nodo.
bool tecla_gateway_command_wire_config_frame(
    const tecla_gateway_command_t *queue_command,
    const uint8_t node_boot_id[16],
    uint32_t dispatch_seq,
    uint8_t *frame_out,
    size_t frame_capacity,
    size_t *frame_length_out);

#endif
