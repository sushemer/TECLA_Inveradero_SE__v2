#ifndef TECLA_NODE_RADIO_CHANNEL_NVS_H
#define TECLA_NODE_RADIO_CHANNEL_NVS_H

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"

esp_err_t tecla_node_radio_channel_nvs_load(uint8_t *channel, bool *found);
esp_err_t tecla_node_radio_channel_nvs_save(uint8_t channel);

#endif
