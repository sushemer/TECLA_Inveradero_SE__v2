#include "battery_cadence.h"

#include <math.h>
#include <stddef.h>

#include "battery_cadence_config.h"

void tecla_battery_cadence_get_default_config(
    tecla_battery_cadence_config_t *config_out)
{
    if (config_out == NULL) return;
    *config_out = (tecla_battery_cadence_config_t){
        .high_threshold_percent = CONFIG_TECLA_BATTERY_HIGH_THRESHOLD_PERCENT,
        .mid_threshold_percent = CONFIG_TECLA_BATTERY_MID_THRESHOLD_PERCENT,
        .low_threshold_percent = CONFIG_TECLA_BATTERY_LOW_THRESHOLD_PERCENT,
        .high_interval_seconds = CONFIG_TECLA_BATTERY_HIGH_INTERVAL_SECONDS,
        .mid_interval_seconds = CONFIG_TECLA_BATTERY_MID_INTERVAL_SECONDS,
        .low_interval_seconds = CONFIG_TECLA_BATTERY_LOW_INTERVAL_SECONDS,
        .critical_interval_seconds = CONFIG_TECLA_BATTERY_CRITICAL_INTERVAL_SECONDS,
        .fixed_power_interval_seconds = CONFIG_TECLA_BATTERY_FIXED_POWER_INTERVAL_SECONDS,
        .no_battery_interval_seconds = CONFIG_TECLA_BATTERY_NO_BATTERY_INTERVAL_SECONDS,
    };
    if (tecla_battery_cadence_config_valid(config_out)) return;
    // Menuconfig incoherente: se usan los valores de fábrica completos.
    *config_out = (tecla_battery_cadence_config_t){
        .high_threshold_percent = TECLA_BATTERY_FACTORY_HIGH_THRESHOLD_PERCENT,
        .mid_threshold_percent = TECLA_BATTERY_FACTORY_MID_THRESHOLD_PERCENT,
        .low_threshold_percent = TECLA_BATTERY_FACTORY_LOW_THRESHOLD_PERCENT,
        .high_interval_seconds = TECLA_BATTERY_FACTORY_HIGH_INTERVAL_SECONDS,
        .mid_interval_seconds = TECLA_BATTERY_FACTORY_MID_INTERVAL_SECONDS,
        .low_interval_seconds = TECLA_BATTERY_FACTORY_LOW_INTERVAL_SECONDS,
        .critical_interval_seconds = TECLA_BATTERY_FACTORY_CRITICAL_INTERVAL_SECONDS,
        .fixed_power_interval_seconds = TECLA_BATTERY_FACTORY_FIXED_POWER_INTERVAL_SECONDS,
        .no_battery_interval_seconds = TECLA_BATTERY_FACTORY_NO_BATTERY_INTERVAL_SECONDS,
    };
}

bool tecla_battery_cadence_config_valid(
    const tecla_battery_cadence_config_t *config)
{
    if (config == NULL || config->low_threshold_percent >=
            config->mid_threshold_percent ||
        config->mid_threshold_percent >= config->high_threshold_percent ||
        config->high_threshold_percent >= 100U)
        return false;
    const uint32_t intervals[] = {
        config->high_interval_seconds,
        config->mid_interval_seconds,
        config->low_interval_seconds,
        config->critical_interval_seconds,
        config->fixed_power_interval_seconds,
        config->no_battery_interval_seconds,
    };
    for (size_t i = 0U; i < sizeof(intervals) / sizeof(intervals[0]); ++i) {
        if (intervals[i] < TECLA_BATTERY_CADENCE_MIN_SECONDS ||
            intervals[i] > TECLA_BATTERY_CADENCE_MAX_SECONDS) return false;
    }
    return config->high_interval_seconds <= config->mid_interval_seconds &&
        config->mid_interval_seconds <= config->low_interval_seconds &&
        config->low_interval_seconds <= config->critical_interval_seconds;
}

bool tecla_battery_cadence_for_percent(bool measurement_valid,
                                        float percent,
                                        uint32_t *interval_seconds_out)
{
    tecla_battery_cadence_config_t config = {0};
    tecla_battery_cadence_get_default_config(&config);
    return tecla_battery_cadence_for_percent_with_config(measurement_valid,
        percent, &config, interval_seconds_out);
}

bool tecla_battery_cadence_for_percent_with_config(bool measurement_valid,
    float percent, const tecla_battery_cadence_config_t *config,
    uint32_t *interval_seconds_out)
{
    if (interval_seconds_out == 0 || !measurement_valid || !isfinite(percent) ||
        percent < 0.0f || percent > 100.0f ||
        !tecla_battery_cadence_config_valid(config)) return false;

    if (percent > (float)config->high_threshold_percent)
        *interval_seconds_out = config->high_interval_seconds;
    else if (percent > (float)config->mid_threshold_percent)
        *interval_seconds_out = config->mid_interval_seconds;
    else if (percent > (float)config->low_threshold_percent)
        *interval_seconds_out = config->low_interval_seconds;
    else
        *interval_seconds_out = config->critical_interval_seconds;
    return true;
}

bool tecla_battery_cadence_local_interval(
    const tecla_battery_cadence_config_t *config, bool fixed_power,
    bool battery_percent_valid, float battery_percent,
    uint32_t *interval_seconds_out)
{
    if (interval_seconds_out == NULL || !tecla_battery_cadence_config_valid(config))
        return false;
    if (fixed_power) {
        *interval_seconds_out = config->fixed_power_interval_seconds;
        return true;
    }
    if (battery_percent_valid &&
        tecla_battery_cadence_for_percent_with_config(true, battery_percent,
            config, interval_seconds_out))
        return true;
    *interval_seconds_out = config->no_battery_interval_seconds;
    return true;
}

static bool sample_interval_valid(uint32_t seconds)
{
    return seconds >= 30U && seconds <= 65535U;
}

bool tecla_battery_cadence_plan(bool operational,
    uint32_t configured_sample_interval_seconds,
    uint32_t configured_management_interval_seconds,
    bool battery_percent_valid, float battery_percent,
    tecla_battery_cadence_plan_t *plan_out)
{
    tecla_battery_cadence_config_t config = {0};
    tecla_battery_cadence_get_default_config(&config);
    return tecla_battery_cadence_plan_with_config(operational,
        configured_sample_interval_seconds,
        configured_management_interval_seconds, battery_percent_valid,
        battery_percent, &config, plan_out);
}

bool tecla_battery_cadence_plan_with_config(bool operational,
    uint32_t configured_sample_interval_seconds,
    uint32_t configured_management_interval_seconds,
    bool battery_percent_valid, float battery_percent,
    const tecla_battery_cadence_config_t *config,
    tecla_battery_cadence_plan_t *plan_out)
{
    if (plan_out == 0 ||
        !tecla_battery_cadence_config_valid(config) ||
        !sample_interval_valid(configured_sample_interval_seconds) ||
        configured_management_interval_seconds < 60U ||
        configured_management_interval_seconds > 86400U)
        return false;

    *plan_out = (tecla_battery_cadence_plan_t){
        .sample_interval_seconds = configured_sample_interval_seconds,
        .management_interval_seconds = configured_management_interval_seconds,
        .next_wake_interval_seconds = 0U,
        .battery_interval_used = false,
    };
    if (battery_percent_valid) {
        uint32_t battery_interval = 0U;
        if (!tecla_battery_cadence_for_percent_with_config(true, battery_percent,
                config, &battery_interval))
            return false;
        // Las cadencias explícitas menores de 10 min se conservan en pruebas.
        if (operational && configured_sample_interval_seconds >= 600U &&
            battery_interval > plan_out->sample_interval_seconds)
            plan_out->sample_interval_seconds = battery_interval;
        if (battery_interval > plan_out->management_interval_seconds)
            plan_out->management_interval_seconds = battery_interval;
        plan_out->battery_interval_used = true;
    }

    if (!operational) {
        plan_out->next_wake_interval_seconds =
            plan_out->management_interval_seconds;
    } else {
        // El nodo operativo ya consulta al gateway cuando despierta para medir.
        // Una gestión más frecuente no debe añadir despertares que gasten batería.
        // Se conserva una gestión más lenta, pero nunca despierta antes de medir.
        if (plan_out->management_interval_seconds <
            plan_out->sample_interval_seconds)
            plan_out->management_interval_seconds =
                plan_out->sample_interval_seconds;
        plan_out->next_wake_interval_seconds = plan_out->sample_interval_seconds;
    }
    return true;
}

bool tecla_battery_cadence_due_interval(bool operational,
    uint32_t configured_sample_interval_seconds,
    uint32_t configured_management_interval_seconds,
    bool battery_percent_valid, float battery_percent,
    uint32_t *interval_seconds_out)
{
    tecla_battery_cadence_config_t config = {0};
    tecla_battery_cadence_get_default_config(&config);
    return tecla_battery_cadence_due_interval_with_config(operational,
        configured_sample_interval_seconds,
        configured_management_interval_seconds, battery_percent_valid,
        battery_percent, &config, interval_seconds_out);
}

bool tecla_battery_cadence_due_interval_with_config(bool operational,
    uint32_t configured_sample_interval_seconds,
    uint32_t configured_management_interval_seconds,
    bool battery_percent_valid, float battery_percent,
    const tecla_battery_cadence_config_t *config,
    uint32_t *interval_seconds_out)
{
    if (interval_seconds_out == 0) return false;
    tecla_battery_cadence_plan_t plan = {0};
    if (!tecla_battery_cadence_plan_with_config(operational,
            configured_sample_interval_seconds,
            configured_management_interval_seconds,
            battery_percent_valid, battery_percent, config, &plan))
        return false;
    *interval_seconds_out = operational
        ? plan.sample_interval_seconds : plan.management_interval_seconds;
    return true;
}
