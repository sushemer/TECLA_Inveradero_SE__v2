#ifndef TECLA_BATTERY_CADENCE_H
#define TECLA_BATTERY_CADENCE_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint8_t high_threshold_percent;
    uint8_t mid_threshold_percent;
    uint8_t low_threshold_percent;
    uint32_t high_interval_seconds;
    uint32_t mid_interval_seconds;
    uint32_t low_interval_seconds;
    uint32_t critical_interval_seconds;
} tecla_battery_cadence_config_t;

void tecla_battery_cadence_get_default_config(
    tecla_battery_cadence_config_t *config_out);
bool tecla_battery_cadence_config_valid(
    const tecla_battery_cadence_config_t *config);

// Devuelve el intervalo de menuconfig. Si el porcentaje no es válido, deja la salida sin cambios.
bool tecla_battery_cadence_for_percent(bool measurement_valid,
                                        float percent,
                                        uint32_t *interval_seconds_out);
bool tecla_battery_cadence_for_percent_with_config(bool measurement_valid,
    float percent, const tecla_battery_cadence_config_t *config,
    uint32_t *interval_seconds_out);

typedef struct {
    uint32_t sample_interval_seconds;
    uint32_t management_interval_seconds;
    uint32_t next_wake_interval_seconds;
    bool battery_interval_used;
} tecla_battery_cadence_plan_t;

// Cálculo común de nodo y gateway. La batería puede alargar ambos intervalos.
// En modo operativo, gestión no despierta antes que la siguiente medición.
bool tecla_battery_cadence_plan(bool operational,
    uint32_t configured_sample_interval_seconds,
    uint32_t configured_management_interval_seconds,
    bool battery_percent_valid, float battery_percent,
    tecla_battery_cadence_plan_t *plan_out);
bool tecla_battery_cadence_plan_with_config(bool operational,
    uint32_t configured_sample_interval_seconds,
    uint32_t configured_management_interval_seconds,
    bool battery_percent_valid, float battery_percent,
    const tecla_battery_cadence_config_t *config,
    tecla_battery_cadence_plan_t *plan_out);

// Intervalo que usa el gateway para decidir cuándo solicitar otra lectura.
// En mantenimiento usa la cadencia de gestión.
bool tecla_battery_cadence_due_interval(bool operational,
    uint32_t configured_sample_interval_seconds,
    uint32_t configured_management_interval_seconds,
    bool battery_percent_valid, float battery_percent,
    uint32_t *interval_seconds_out);
bool tecla_battery_cadence_due_interval_with_config(bool operational,
    uint32_t configured_sample_interval_seconds,
    uint32_t configured_management_interval_seconds,
    bool battery_percent_valid, float battery_percent,
    const tecla_battery_cadence_config_t *config,
    uint32_t *interval_seconds_out);

#endif
