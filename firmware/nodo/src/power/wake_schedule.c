#include "wake_schedule.h"

#include <stddef.h>

#include "battery_policy.h"
#include "battery_cadence.h"

static bool sample_interval_valid(uint32_t seconds)
{
    return seconds >= 30U && seconds <= 65535U;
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

    tecla_battery_cadence_plan_t plan = {0};
    if (!tecla_battery_cadence_plan(node_operational,
            configured_sample_interval_seconds,
            management_poll_interval_seconds, battery_percent_valid,
            battery_percent, &plan))
        return battery_percent_valid
            ? TECLA_NODE_WAKE_SCHEDULE_INVALID_BATTERY_PERCENT
            : TECLA_NODE_WAKE_SCHEDULE_INVALID_ARGUMENT;
    schedule_out->sample_interval_seconds = plan.sample_interval_seconds;
    schedule_out->next_wake_interval_seconds = plan.next_wake_interval_seconds;
    schedule_out->battery_interval_used = plan.battery_interval_used;
    return TECLA_NODE_WAKE_SCHEDULE_OK;
}
