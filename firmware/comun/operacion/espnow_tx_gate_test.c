#include <assert.h>
#include <stdio.h>

#include "espnow_tx_gate.h"

int main(void)
{
    tecla_espnow_tx_gate_t gate;
    tecla_espnow_tx_gate_init(&gate);
    assert(gate.state == TECLA_ESPNOW_TX_GATE_IDLE);

    assert(tecla_espnow_tx_gate_begin(&gate));
    assert(tecla_espnow_tx_gate_is_in_flight(&gate));
    assert(!tecla_espnow_tx_gate_begin(&gate));
    assert(tecla_espnow_tx_gate_complete(&gate, true));
    assert(!tecla_espnow_tx_gate_complete(&gate, false));
    bool sent = false;
    assert(tecla_espnow_tx_gate_finish(&gate, &sent));
    assert(sent);
    assert(gate.state == TECLA_ESPNOW_TX_GATE_IDLE);

    assert(tecla_espnow_tx_gate_begin(&gate));
    assert(tecla_espnow_tx_gate_complete(&gate, false));
    assert(tecla_espnow_tx_gate_finish(&gate, &sent));
    assert(!sent);
    /* Once a late failed callback is consumed, the next requested frame may send. */
    assert(tecla_espnow_tx_gate_begin(&gate));
    assert(tecla_espnow_tx_gate_complete(&gate, true));
    assert(tecla_espnow_tx_gate_finish(&gate, &sent));
    assert(sent);

    assert(tecla_espnow_tx_gate_begin(&gate));
    /* A local timeout must keep the send locked until its late callback. */
    assert(!tecla_espnow_tx_gate_begin(&gate));
    assert(tecla_espnow_tx_gate_complete(&gate, true));
    assert(tecla_espnow_tx_gate_finish(&gate, &sent));
    assert(sent);

    assert(tecla_espnow_tx_gate_begin(&gate));
    assert(tecla_espnow_tx_gate_cancel(&gate));
    assert(!tecla_espnow_tx_gate_is_in_flight(&gate));
    assert(!tecla_espnow_tx_gate_finish(&gate, &sent));
    assert(!tecla_espnow_tx_gate_complete(&gate, true));
    puts("PASS: one ESP-NOW send at a time, callback result and late callback recovery");
    return 0;
}
