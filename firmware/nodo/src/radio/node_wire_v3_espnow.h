#ifndef TECLA_NODE_WIRE_V3_ESPNOW_H
#define TECLA_NODE_WIRE_V3_ESPNOW_H

#include <stdint.h>

#include "esp_err.h"
#include "../configuracion/configuracion_remota.h"
#include "../sensors/lectura_sensores.h"
#include "../power/battery_adc_espidf.h"

esp_err_t tecla_node_wire_v3_radio_start(uint32_t firmware_node_id);
/* Announces the compiled sensor capabilities, sends one wake HEARTBEAT, and
 * waits a bounded window for the gateway's correlated sample/skip response. */
esp_err_t tecla_node_wire_v3_radio_rendezvous(
    tecla_configuracion_nodo_t *configuration,
    const tecla_battery_reading_t *battery,
    bool *sample_requested,
    uint32_t *wake_seq,
    uint32_t *next_wake_interval_seconds);
uint32_t tecla_node_wire_v3_radio_management_poll_interval_s(
    uint32_t fallback_seconds);
esp_err_t tecla_node_wire_v3_radio_send_sample(
    const tecla_configuracion_nodo_t *configuration,
    const tecla_resultado_sensores_t *sample,
    uint32_t wake_seq,
    const tecla_battery_reading_t *battery);

#endif
