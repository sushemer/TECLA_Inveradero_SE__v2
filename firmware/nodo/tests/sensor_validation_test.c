#include "../src/sensors/sensor_validation.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>

int main(void)
{
    assert(tecla_medicion_es_plausible(TECLA_SENSOR_VALUE_ANALOG_MILLIVOLTS, 0.0f));
    assert(tecla_medicion_es_plausible(TECLA_SENSOR_VALUE_ANALOG_MILLIVOLTS, 4095.875f));
    assert(!tecla_medicion_es_plausible(TECLA_SENSOR_VALUE_ANALOG_MILLIVOLTS, -0.1f));
    assert(!tecla_medicion_es_plausible(TECLA_SENSOR_VALUE_ANALOG_MILLIVOLTS, 4096.0f));
    assert(!tecla_medicion_es_plausible(TECLA_SENSOR_VALUE_ANALOG_MILLIVOLTS, NAN));
    assert(tecla_medicion_es_plausible(TECLA_TIPO_VALOR_HUMEDAD_SUELO, 0.0f));
    assert(tecla_medicion_es_plausible(TECLA_TIPO_VALOR_HUMEDAD_SUELO, 100.0f));
    assert(!tecla_medicion_es_plausible(TECLA_TIPO_VALOR_HUMEDAD_SUELO, -0.1f));
    assert(!tecla_medicion_es_plausible(TECLA_TIPO_VALOR_HUMEDAD_SUELO, 100.1f));
    assert(!tecla_medicion_es_plausible(TECLA_TIPO_VALOR_HUMEDAD_SUELO, NAN));

    float percent = -1.0f;
    assert(!tecla_sen0193_porcentaje_validado(700.0f, 1000U, 400U, 150U, 0U,
        false, true, &percent));
    assert(!tecla_sen0193_porcentaje_validado(700.0f, 1000U, 400U, 150U, 0U,
        true, false, &percent));
    assert(!tecla_sen0193_porcentaje_validado(700.0f, 0U, 0U, 150U, 0U,
        true, true, &percent));
    assert(!tecla_sen0193_porcentaje_validado(700.0f, 400U, 1000U, 150U, 0U,
        true, true, &percent));
    assert(tecla_sen0193_porcentaje_validado(1000.0f, 1000U, 400U, 150U, 0U,
        true, true, &percent));
    assert(fabsf(percent - 0.0f) < 0.01f);
    assert(tecla_sen0193_porcentaje_validado(400.0f, 1000U, 400U, 150U, 0U,
        true, true, &percent));
    assert(fabsf(percent - 100.0f) < 0.01f);
    assert(!tecla_sen0193_porcentaje_validado(599.0f, 2718U, 982U, 150U, 0U,
        true, true, &percent));
    assert(!tecla_sen0193_porcentaje_validado(0.5f, 2718U, 982U, 150U, 0U,
        true, true, &percent));
    assert(tecla_sen0193_porcentaje_validado(2718.5f, 2596U, 925U, 150U, 0U,
        true, true, &percent));
    assert(fabsf(percent - 0.0f) < 0.01f);
    assert(tecla_sen0193_porcentaje_validado(2728.0f, 2596U, 925U, 150U, 0U,
        true, true, &percent));
    assert(fabsf(percent - 0.0f) < 0.01f);
    assert(!tecla_sen0193_porcentaje_validado(2747.0f, 2596U, 925U, 150U, 0U,
        true, true, &percent));
    assert(tecla_sen0193_porcentaje_validado(1991.5f, 2596U, 925U, 150U, 0U,
        true, true, &percent));
    assert(fabsf(percent - 36.18f) < 0.05f);
    assert(tecla_sen0193_porcentaje_validado(925.0f, 2596U, 925U, 150U, 0U,
        true, true, &percent));
    assert(fabsf(percent - 100.0f) < 0.01f);
    assert(tecla_sen0193_porcentaje_validado(2714.7f, 2718U, 977U, 150U, 0U,
        true, true, &percent));
    assert(fabsf(percent - 0.19f) < 0.02f);
    assert(tecla_sen0193_porcentaje_validado(700.0f, 1000U, 400U, 150U, 0U,
        true, true, &percent));
    assert(fabsf(percent - 50.0f) < 0.01f);
    assert(!tecla_sen0193_porcentaje_validado(NAN, 1000U, 400U, 150U, 0U,
        true, true, &percent));
    assert(!tecla_sen0193_porcentaje_validado(4096.0f, 1000U, 400U, 150U, 0U,
        true, true, &percent));
    assert(!tecla_sen0193_porcentaje_validado(700.0f, 1000U, 400U, 150U, 0U,
        true, true, NULL));
    puts("PASS sensor_validation_requires_calibration_presence_and_stable_signal");
    return 0;
}
