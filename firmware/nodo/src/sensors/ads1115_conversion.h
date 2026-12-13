#ifndef TECLA_ADS1115_CONVERSION_H
#define TECLA_ADS1115_CONVERSION_H

#include <stdbool.h>
#include <stdint.h>

#define TECLA_ADS1115_SINGLE_ENDED_FULL_SCALE_MV 4096.0f

/* ADS1115 single-ended conversion at PGA +/-4.096 V: 0.125 mV/count. */
bool tecla_ads1115_raw_a_millivolts(int16_t raw_count, float *millivolts_out);

#endif
