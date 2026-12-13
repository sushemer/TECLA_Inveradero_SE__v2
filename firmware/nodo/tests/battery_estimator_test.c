#include <assert.h>
#include <stdint.h>
#include <stdio.h>

#include "../src/power/battery_estimator.h"

int main(void)
{
    uint16_t reconstructed_mv = UINT16_MAX;
    assert(tecla_battery_reconstruct_voltage_mv(1000U, 220000U, 100000U,
        &reconstructed_mv) == TECLA_BATTERY_ESTIMATE_OK);
    assert(reconstructed_mv == 3200U);

    assert(tecla_battery_reconstruct_voltage_mv(1100U, 220000U, 100000U,
        &reconstructed_mv) == TECLA_BATTERY_ESTIMATE_OK);
    assert(reconstructed_mv == 3520U);

    assert(tecla_battery_reconstruct_voltage_mv(1000U, 100000U, 100000U,
        &reconstructed_mv) == TECLA_BATTERY_ESTIMATE_OK);
    assert(reconstructed_mv == 2000U);

    assert(tecla_battery_reconstruct_voltage_mv(0U, 220000U, 100000U,
        &reconstructed_mv) == TECLA_BATTERY_ESTIMATE_OK);
    assert(reconstructed_mv == 0U);
    assert(!tecla_battery_wire_voltage_valid(reconstructed_mv));
    assert(tecla_battery_reconstruct_voltage_mv(1000U, 0U, 100000U,
        &reconstructed_mv) == TECLA_BATTERY_ESTIMATE_INVALID_RANGE);
    assert(tecla_battery_reconstruct_voltage_mv(1000U, 220000U, 0U,
        &reconstructed_mv) == TECLA_BATTERY_ESTIMATE_INVALID_RANGE);
    assert(tecla_battery_reconstruct_voltage_mv(1000U, 2000000U, 100000U,
        &reconstructed_mv) == TECLA_BATTERY_ESTIMATE_INVALID_RANGE);
    assert(tecla_battery_reconstruct_voltage_mv(1000U, 220000U, 100000U,
        NULL) == TECLA_BATTERY_ESTIMATE_INVALID_ARGUMENT);

    uint8_t percent = UINT8_MAX;
    assert(tecla_battery_estimate_percent(2500U, 2500U, 3650U, &percent) ==
        TECLA_BATTERY_ESTIMATE_OK && percent == 0U);
    assert(tecla_battery_estimate_percent(3075U, 2500U, 3650U, &percent) ==
        TECLA_BATTERY_ESTIMATE_OK && percent == 50U);
    assert(tecla_battery_estimate_percent(3650U, 2500U, 3650U, &percent) ==
        TECLA_BATTERY_ESTIMATE_OK && percent == 100U);
    assert(tecla_battery_estimate_percent(2400U, 2500U, 3650U, &percent) ==
        TECLA_BATTERY_ESTIMATE_OK && percent == 0U);
    assert(tecla_battery_estimate_percent(3700U, 2500U, 3650U, &percent) ==
        TECLA_BATTERY_ESTIMATE_OK && percent == 100U);
    assert(tecla_battery_estimate_percent(3000U, 3650U, 2500U, &percent) ==
        TECLA_BATTERY_ESTIMATE_INVALID_RANGE);
    assert(tecla_battery_estimate_percent(3000U, 2500U, 3650U, NULL) ==
        TECLA_BATTERY_ESTIMATE_INVALID_ARGUMENT);

    assert(!tecla_battery_wire_voltage_valid(26U));
    assert(!tecla_battery_wire_voltage_valid(1999U));
    assert(tecla_battery_wire_voltage_valid(2000U));
    assert(tecla_battery_wire_voltage_valid(3650U));
    assert(tecla_battery_wire_voltage_valid(6000U));
    assert(!tecla_battery_wire_voltage_valid(6001U));

    puts("PASS battery_divider_estimate_and_radio_voltage_range");
    return 0;
}
