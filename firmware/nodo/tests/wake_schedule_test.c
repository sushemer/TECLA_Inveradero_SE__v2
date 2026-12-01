#include <assert.h>
#include <stdio.h>

#include "wake_schedule.h"

static tecla_node_wake_schedule_t schedule(
    bool operational, uint32_t configured, uint32_t management,
    bool battery_valid, float battery_percent)
{
    tecla_node_wake_schedule_t result = {0};
    assert(tecla_node_wake_schedule_compute(operational, configured,
        management, battery_valid, battery_percent, &result) ==
        TECLA_NODE_WAKE_SCHEDULE_OK);
    return result;
}

int main(void)
{
    tecla_node_wake_schedule_t result = schedule(true, 600U, 600U, false, 0.0f);
    assert(result.sample_interval_seconds == 600U);
    assert(result.next_wake_interval_seconds == 600U);
    assert(!result.battery_interval_used);

    result = schedule(true, 3600U, 7200U, true, 50.1f);
    assert(result.sample_interval_seconds == 600U);
    assert(result.next_wake_interval_seconds == 600U);
    assert(result.battery_interval_used);

    result = schedule(true, 600U, 7200U, true, 50.0f);
    assert(result.sample_interval_seconds == 1200U);
    assert(result.next_wake_interval_seconds == 1200U);

    result = schedule(true, 600U, 7200U, true, 25.0f);
    assert(result.sample_interval_seconds == 2400U);
    assert(result.next_wake_interval_seconds == 2400U);

    result = schedule(true, 600U, 600U, true, 10.0f);
    assert(result.sample_interval_seconds == 3600U);
    assert(result.next_wake_interval_seconds == 600U);

    result = schedule(true, 2400U, 300U, false, 0.0f);
    assert(result.sample_interval_seconds == 2400U);
    assert(result.next_wake_interval_seconds == 300U);

    result = schedule(false, 600U, 900U, true, 8.0f);
    assert(result.sample_interval_seconds == 600U);
    assert(result.next_wake_interval_seconds == 900U);
    assert(!result.battery_interval_used);

    tecla_node_wake_schedule_t invalid = {0};
    assert(tecla_node_wake_schedule_compute(true, 601U, 600U, false, 0.0f,
        &invalid) == TECLA_NODE_WAKE_SCHEDULE_INVALID_SAMPLE_INTERVAL);
    assert(tecla_node_wake_schedule_compute(true, 600U, 59U, false, 0.0f,
        &invalid) == TECLA_NODE_WAKE_SCHEDULE_INVALID_MANAGEMENT_INTERVAL);
    assert(tecla_node_wake_schedule_compute(true, 600U, 600U, true, 101.0f,
        &invalid) == TECLA_NODE_WAKE_SCHEDULE_INVALID_BATTERY_PERCENT);
    assert(tecla_node_wake_schedule_compute(true, 600U, 600U, true, 0.0f,
        NULL) == TECLA_NODE_WAKE_SCHEDULE_INVALID_ARGUMENT);

    puts("PASS: battery cadence, manifest fallback, management wake, and admin modes");
    return 0;
}
