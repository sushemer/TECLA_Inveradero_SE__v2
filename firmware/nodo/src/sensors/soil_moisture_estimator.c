#include "soil_moisture_estimator.h"

#include <math.h>
#include <stddef.h>

bool tecla_soil_moisture_estimate_percent(float millivolts,
    uint16_t dry_millivolts, uint16_t wet_millivolts,
    float *percent_out)
{
    if (percent_out == NULL || !isfinite(millivolts) || millivolts < 0.0f ||
        millivolts >= 4096.0f || dry_millivolts <= wet_millivolts)
        return false;

    const float span = (float)(dry_millivolts - wet_millivolts);
    float percent = ((float)dry_millivolts - millivolts) * 100.0f / span;
    if (percent < 0.0f) percent = 0.0f;
    if (percent > 100.0f) percent = 100.0f;
    *percent_out = percent;
    return true;
}
