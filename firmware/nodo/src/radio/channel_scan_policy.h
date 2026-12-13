#ifndef TECLA_NODE_CHANNEL_SCAN_POLICY_H
#define TECLA_NODE_CHANNEL_SCAN_POLICY_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint8_t preferred_channel;
    uint8_t first_channel;
    uint8_t last_channel;
    uint8_t next_channel;
    bool preferred_pending;
} tecla_node_channel_scan_t;

bool tecla_node_channel_scan_init(tecla_node_channel_scan_t *scan,
                                  uint8_t preferred_channel,
                                  uint8_t first_channel,
                                  uint8_t last_channel);
bool tecla_node_channel_scan_next(tecla_node_channel_scan_t *scan,
                                  uint8_t *channel_out);

#endif
