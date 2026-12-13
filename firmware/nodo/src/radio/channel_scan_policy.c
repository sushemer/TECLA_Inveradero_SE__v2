#include "channel_scan_policy.h"

bool tecla_node_channel_scan_init(tecla_node_channel_scan_t *scan,
                                  uint8_t preferred_channel,
                                  uint8_t first_channel,
                                  uint8_t last_channel)
{
    if (scan == 0 || preferred_channel < 1U || preferred_channel > 14U ||
        first_channel < 1U || last_channel > 14U ||
        first_channel > last_channel) return false;

    const bool preferred_in_range = preferred_channel >= first_channel &&
        preferred_channel <= last_channel;
    *scan = (tecla_node_channel_scan_t){
        .preferred_channel = preferred_channel,
        .first_channel = first_channel,
        .last_channel = last_channel,
        .next_channel = first_channel,
        .preferred_pending = preferred_in_range,
    };
    return true;
}

bool tecla_node_channel_scan_next(tecla_node_channel_scan_t *scan,
                                  uint8_t *channel_out)
{
    if (scan == 0 || channel_out == 0) return false;
    if (scan->preferred_pending) {
        scan->preferred_pending = false;
        *channel_out = scan->preferred_channel;
        return true;
    }

    while (scan->next_channel <= scan->last_channel) {
        const uint8_t candidate = scan->next_channel++;
        if (candidate == scan->preferred_channel) continue;
        *channel_out = candidate;
        return true;
    }
    return false;
}
