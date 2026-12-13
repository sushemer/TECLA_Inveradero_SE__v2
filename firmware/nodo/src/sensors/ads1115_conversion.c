#include "ads1115_conversion.h"

bool tecla_ads1115_raw_a_millivolts(int16_t raw_count, float *millivolts_out)
{
    if (millivolts_out == 0 || raw_count < 0) return false;
    *millivolts_out = (float)raw_count * 0.125f;
    return *millivolts_out < TECLA_ADS1115_SINGLE_ENDED_FULL_SCALE_MV;
}
