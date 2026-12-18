#ifndef TECLA_SENSOR_VALIDATION_H
#define TECLA_SENSOR_VALIDATION_H

#include <stdbool.h>
#include <stdint.h>

#include "tecla_protocol.h"

/* Diagnóstico que viaja al gateway y queda local-only; no es humedad ni API. */
#define TECLA_SENSOR_VALUE_ANALOG_MILLIVOLTS \
    TECLA_TIPO_VALOR_DIAGNOSTICO_MILLIVOLTS

/* Plausibility checks only; the SEN0193 percent remains an estimate until each
 * probe and its installation are calibrated. */
bool tecla_medicion_es_plausible(uint8_t tipo_valor, float valor);

/* Solo entrega porcentaje si hay calibracion, presencia validada y señal estable.
 * Zonas muertas: entre seco y seco + dry_margin da 0 %; entre mojado − wet_margin
 * y mojado da 100 %. Fuera de [mojado − wet_margin, seco + dry_margin] es inválida. */
bool tecla_sen0193_porcentaje_validado(float median_millivolts,
    uint16_t dry_millivolts, uint16_t wet_millivolts,
    uint16_t dry_margin_millivolts, uint16_t wet_margin_millivolts,
    bool presence_validated, bool stable_analog_signal, float *percent);

#endif
