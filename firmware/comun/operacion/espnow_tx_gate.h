#ifndef TECLA_ESPNOW_TX_GATE_H
#define TECLA_ESPNOW_TX_GATE_H

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    TECLA_ESPNOW_TX_GATE_IDLE = 0,
    TECLA_ESPNOW_TX_GATE_IN_FLIGHT = 1,
    TECLA_ESPNOW_TX_GATE_COMPLETED = 2
} tecla_espnow_tx_gate_state_t;

typedef struct {
    tecla_espnow_tx_gate_state_t state;
    bool last_send_succeeded;
} tecla_espnow_tx_gate_t;

void tecla_espnow_tx_gate_init(tecla_espnow_tx_gate_t *gate);
bool tecla_espnow_tx_gate_begin(tecla_espnow_tx_gate_t *gate);
bool tecla_espnow_tx_gate_complete(tecla_espnow_tx_gate_t *gate,
                                   bool mac_send_succeeded);
bool tecla_espnow_tx_gate_cancel(tecla_espnow_tx_gate_t *gate);
bool tecla_espnow_tx_gate_finish(tecla_espnow_tx_gate_t *gate,
                                 bool *mac_send_succeeded_out);
bool tecla_espnow_tx_gate_is_in_flight(const tecla_espnow_tx_gate_t *gate);

#endif
