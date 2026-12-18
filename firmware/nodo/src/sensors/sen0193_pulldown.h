#ifndef TECLA_SEN0193_PULLDOWN_H
#define TECLA_SEN0193_PULLDOWN_H

#include <stdbool.h>
#include <stdint.h>

/*
 * Compensación del pull-down en la salida de la SEN0193.
 * La sonda se modela como una fuente Voc con impedancia de salida
 * Rs = a + b·Voc (a en Ω, b en mΩ por mV). Con un pull-down R a GND:
 *   Vmed = Voc·R / (R + Rs)   =>   Voc = Vmed·(R + a) / (R − Vmed·b)
 * La calibración seco/mojado se guarda como Voc (sin resistencia); el % se
 * calcula sobre la Voc estimada. Con R = 0 no hay compensación: Voc = Vmed.
 */
typedef struct {
    uint32_t pulldown_ohms;          /* 0 = sin pull-down */
    uint32_t rs_base_ohms;           /* a */
    uint32_t rs_slope_milliohm_per_mv; /* b × 1000 */
} tecla_sen0193_pulldown_t;

/* Voc estimada desde los mV medidos. false si el denominador es <= 0 o la
 * entrada no es válida. */
bool tecla_sen0193_voc_desde_medido(const tecla_sen0193_pulldown_t *modelo,
    float medido_mv, float *voc_mv);

/* mV que se medirían con el pull-down para una Voc dada (seco/mojado efectivos). */
bool tecla_sen0193_medido_desde_voc(const tecla_sen0193_pulldown_t *modelo,
    float voc_mv, float *medido_mv);

#endif
