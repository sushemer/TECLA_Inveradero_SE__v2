#pragma once

#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

/* Call after esp_now_init(). This waits for the MAC callback, not an
 * application-level ACK from the receiving node. */
esp_err_t tecla_gateway_espnow_tx_start(void);
esp_err_t tecla_gateway_espnow_tx_send_and_wait(
    const uint8_t destination_mac[6], const uint8_t *frame, size_t frame_len);