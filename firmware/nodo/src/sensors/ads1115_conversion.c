#include "ads1115_conversion.h"

bool tecla_ads1115_raw_a_millivolts(int16_t raw_count, float *millivolts_out)
{
    if (millivolts_out == 0 || raw_count < TECLA_ADS1115_NEGATIVE_OFFSET_MIN_COUNTS)
        return false;
    /* Una entrada a 0 V (pull-down sin sonda) puede dar unas cuentas negativas
     * por el offset del ADS; se toman como 0 mV en vez de lectura inválida. */
    if (raw_count < 0) raw_count = 0;
    *millivolts_out = (float)raw_count * 0.125f;
    return *millivolts_out < TECLA_ADS1115_SINGLE_ENDED_FULL_SCALE_MV;
}
