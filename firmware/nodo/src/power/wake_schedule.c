#include "wake_schedule.h"

#include <stddef.h>

#include "battery_policy.h"

static bool sample_interval_valid(uint32_t seconds)
{
    return seconds == 600U || seconds == 1200U || seconds == 2400U ||
        seconds == 3600U;
}

tecla_node_wake_schedule_status_t tecla_node_wake_schedule_compute(
    bool node_operational,
    uint32_t configured_sample_interval_seconds,
    uint32_t management_poll_interval_seconds,
    bool battery_percent_valid,
    float battery_percent,
    tecla_node_wake_schedule_t *schedule_out)
{
    if (schedule_out == NULL) return TECLA_NODE_WAKE_SCHEDULE_INVALID_ARGUMENT;
    *schedule_out = (tecla_node_wake_schedule_t){0};
    if (!sample_interval_valid(configured_sample_interval_seconds))
        return TECLA_NODE_WAKE_SCHEDULE_INVALID_SAMPLE_INTERVAL;
    if (management_poll_interval_seconds < 60U ||
        management_poll_interval_seconds > 86400U)
        return TECLA_NODE_WAKE_SCHEDULE_INVALID_MANAGEMENT_INTERVAL;

    uint32_t sample_interval = configured_sample_interval_seconds;
    if (node_operational && battery_percent_valid) {
        const tecla_battery_interval_decision_t decision =
            tecla_battery_interval_for_percent(true, battery_percent,
                                                &sample_interval);
        if (decision != TECLA_BATTERY_INTERVAL_SELECTED)
            return TECLA_NODE_WAKE_SCHEDULE_INVALID_BATTERY_PERCENT;
        schedule_out->battery_interval_used = true;
    }

    schedule_out->sample_interval_seconds = sample_interval;
    if (!node_operational) {
        schedule_out->next_wake_interval_seconds =
            management_poll_interval_seconds;
    } else {
        schedule_out->next_wake_interval_seconds =
            sample_interval < management_poll_interval_seconds
                ? sample_interval : management_poll_interval_seconds;
    }
    return TECLA_NODE_WAKE_SCHEDULE_OK;
}
