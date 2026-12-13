#pragma once

#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

// Llamar después de esp_now_init(). Espera el callback MAC, no el ACK de
// aplicación del nodo receptor.
esp_err_t tecla_gateway_espnow_tx_start(void);
esp_err_t tecla_gateway_espnow_tx_send_and_wait(
    const uint8_t destination_mac[6], const uint8_t *frame, size_t frame_len);
