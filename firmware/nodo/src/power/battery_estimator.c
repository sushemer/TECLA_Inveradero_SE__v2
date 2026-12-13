#include "battery_estimator.h"

tecla_battery_estimate_status_t tecla_battery_reconstruct_voltage_mv(
    uint16_t adc_millivolts,
    uint32_t divider_top_ohms,
    uint32_t divider_bottom_ohms,
    uint16_t *battery_millivolts_out)
{
    if (battery_millivolts_out == 0)
        return TECLA_BATTERY_ESTIMATE_INVALID_ARGUMENT;
    *battery_millivolts_out = 0U;
    if (divider_top_ohms == 0U || divider_bottom_ohms == 0U ||
        divider_top_ohms > 1000000U ||
        divider_bottom_ohms > 1000000U)
        return TECLA_BATTERY_ESTIMATE_INVALID_RANGE;

    const uint64_t total_ohms = (uint64_t)divider_top_ohms +
                                (uint64_t)divider_bottom_ohms;
    const uint64_t scaled_mv = (uint64_t)adc_millivolts * total_ohms;
    const uint64_t reconstructed_mv =
        (scaled_mv + divider_bottom_ohms / 2U) / divider_bottom_ohms;
    if (reconstructed_mv >= UINT16_MAX)
        return TECLA_BATTERY_ESTIMATE_INVALID_RANGE;

    *battery_millivolts_out = (uint16_t)reconstructed_mv;
    return TECLA_BATTERY_ESTIMATE_OK;
}

tecla_battery_estimate_status_t tecla_battery_estimate_percent(
    uint16_t battery_millivolts,
    uint16_t empty_millivolts,
    uint16_t full_millivolts,
    uint8_t *percent_out)
{
    if (percent_out == 0) return TECLA_BATTERY_ESTIMATE_INVALID_ARGUMENT;
    if (empty_millivolts == 0U || full_millivolts <= empty_millivolts)
        return TECLA_BATTERY_ESTIMATE_INVALID_RANGE;

    if (battery_millivolts <= empty_millivolts) {
        *percent_out = 0U;
    } else if (battery_millivolts >= full_millivolts) {
        *percent_out = 100U;
    } else {
        const uint32_t numerator =
            (uint32_t)(battery_millivolts - empty_millivolts) * 100U;
        const uint32_t denominator = (uint32_t)(full_millivolts - empty_millivolts);
        *percent_out = (uint8_t)((numerator + denominator / 2U) / denominator);
    }
    return TECLA_BATTERY_ESTIMATE_OK;
}

bool tecla_battery_wire_voltage_valid(uint16_t battery_millivolts)
{
    return battery_millivolts >= TECLA_BATTERY_WIRE_MIN_MV &&
        battery_millivolts <= TECLA_BATTERY_WIRE_MAX_MV;
}
