#ifndef TECLA_SOIL_MOISTURE_ESTIMATOR_H
#define TECLA_SOIL_MOISTURE_ESTIMATOR_H

#include <stdbool.h>
#include <stdint.h>

/* Maps SEN0193 voltage to an indicative 0-100% scale. Endpoints are
 * installation-specific and must be calibrated before operational use. */
bool tecla_soil_moisture_estimate_percent(float millivolts,
    uint16_t dry_millivolts, uint16_t wet_millivolts,
    float *percent_out);

#endif
