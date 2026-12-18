#ifndef TECLA_ADS1115_CONVERSION_H
#define TECLA_ADS1115_CONVERSION_H

#include <stdbool.h>
#include <stdint.h>

#define TECLA_ADS1115_SINGLE_ENDED_FULL_SCALE_MV 4096.0f
/* Offset negativo tolerado: -80 cuentas = -10 mV a 0.125 mV/cuenta. */
#define TECLA_ADS1115_NEGATIVE_OFFSET_MIN_COUNTS (-80)

/* ADS1115 single-ended conversion at PGA +/-4.096 V: 0.125 mV/count.
 * -80..-1 counts (input offset near 0 V) return 0 mV; below -80 is invalid. */
bool tecla_ads1115_raw_a_millivolts(int16_t raw_count, float *millivolts_out);

#endif
