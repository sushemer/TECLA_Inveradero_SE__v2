#include "espnow_tx_gate.h"

#include <stddef.h>

void tecla_espnow_tx_gate_init(tecla_espnow_tx_gate_t *gate)
{
    if (gate == NULL) return;
    gate->state = TECLA_ESPNOW_TX_GATE_IDLE;
    gate->last_send_succeeded = false;
}

bool tecla_espnow_tx_gate_begin(tecla_espnow_tx_gate_t *gate)
{
    if (gate == NULL || gate->state != TECLA_ESPNOW_TX_GATE_IDLE) return false;
    gate->state = TECLA_ESPNOW_TX_GATE_IN_FLIGHT;
    gate->last_send_succeeded = false;
    return true;
}

bool tecla_espnow_tx_gate_complete(tecla_espnow_tx_gate_t *gate,
                                   bool mac_send_succeeded)
{
    if (gate == NULL || gate->state != TECLA_ESPNOW_TX_GATE_IN_FLIGHT)
        return false;
    gate->last_send_succeeded = mac_send_succeeded;
    gate->state = TECLA_ESPNOW_TX_GATE_COMPLETED;
    return true;
}

bool tecla_espnow_tx_gate_cancel(tecla_espnow_tx_gate_t *gate)
{
    if (gate == NULL || gate->state != TECLA_ESPNOW_TX_GATE_IN_FLIGHT)
        return false;
    gate->state = TECLA_ESPNOW_TX_GATE_IDLE;
    gate->last_send_succeeded = false;
    return true;
}

bool tecla_espnow_tx_gate_finish(tecla_espnow_tx_gate_t *gate,
                                 bool *mac_send_succeeded_out)
{
    if (gate == NULL || mac_send_succeeded_out == NULL ||
        gate->state != TECLA_ESPNOW_TX_GATE_COMPLETED) return false;
    *mac_send_succeeded_out = gate->last_send_succeeded;
    gate->state = TECLA_ESPNOW_TX_GATE_IDLE;
    gate->last_send_succeeded = false;
    return true;
}

bool tecla_espnow_tx_gate_is_in_flight(const tecla_espnow_tx_gate_t *gate)
{
    return gate != NULL && gate->state == TECLA_ESPNOW_TX_GATE_IN_FLIGHT;
}
