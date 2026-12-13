#ifndef TECLA_BATTERY_ESTIMATOR_H
#define TECLA_BATTERY_ESTIMATOR_H

#include <stdbool.h>
#include <stdint.h>

#define TECLA_BATTERY_WIRE_MIN_MV 2000U
#define TECLA_BATTERY_WIRE_MAX_MV 6000U

typedef enum {
    TECLA_BATTERY_ESTIMATE_OK = 0,
    TECLA_BATTERY_ESTIMATE_INVALID_ARGUMENT,
    TECLA_BATTERY_ESTIMATE_INVALID_RANGE
} tecla_battery_estimate_status_t;

/* Reconstruct voltage from the calibrated ADC voltage at the divider tap.
 * Rtop is battery+ to ADC; Rbottom is ADC to GND. */
tecla_battery_estimate_status_t tecla_battery_reconstruct_voltage_mv(
    uint16_t adc_millivolts,
    uint32_t divider_top_ohms,
    uint32_t divider_bottom_ohms,
    uint16_t *battery_millivolts_out);

/* Linear voltage estimate for a single LiFePO4 cell. It is an operational
 * estimate, not a calibrated state-of-charge measurement. */
tecla_battery_estimate_status_t tecla_battery_estimate_percent(
    uint16_t battery_millivolts,
    uint16_t empty_millivolts,
    uint16_t full_millivolts,
    uint8_t *percent_out);

/* Range accepted for the percentage estimate. A measured voltage outside it
 * can still be sent for diagnosis, paired with UINT8_MAX percent. */
bool tecla_battery_wire_voltage_valid(uint16_t battery_millivolts);

#endif
