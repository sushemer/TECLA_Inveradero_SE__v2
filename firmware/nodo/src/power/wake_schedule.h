#ifndef TECLA_NODE_WAKE_SCHEDULE_H
#define TECLA_NODE_WAKE_SCHEDULE_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint32_t sample_interval_seconds;
    uint32_t next_wake_interval_seconds;
    bool battery_interval_used;
} tecla_node_wake_schedule_t;

typedef enum {
    TECLA_NODE_WAKE_SCHEDULE_OK = 0,
    TECLA_NODE_WAKE_SCHEDULE_INVALID_ARGUMENT,
    TECLA_NODE_WAKE_SCHEDULE_INVALID_SAMPLE_INTERVAL,
    TECLA_NODE_WAKE_SCHEDULE_INVALID_MANAGEMENT_INTERVAL,
    TECLA_NODE_WAKE_SCHEDULE_INVALID_BATTERY_PERCENT
} tecla_node_wake_schedule_status_t;

/* For an operational node, use the battery-derived sampling cadence when a
 * valid approximate percentage is available; otherwise preserve the manifest's
 * configured cadence. Management wakes can happen earlier, but do not change
 * the chosen sampling cadence. Inactive/maintenance nodes only rendezvous for
 * management and never schedule a productive sample. Battery tiers remain a
 * provisional voltage estimate until calibrated on the installed cell. */
tecla_node_wake_schedule_status_t tecla_node_wake_schedule_compute(
    bool node_operational,
    uint32_t configured_sample_interval_seconds,
    uint32_t management_poll_interval_seconds,
    bool battery_percent_valid,
    float battery_percent,
    tecla_node_wake_schedule_t *schedule_out);

#endif
