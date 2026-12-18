#include "../src/sensors/sen0193_pulldown.h"
#include "../src/sensors/sensor_validation.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>

static int cerca(float a, float b, float tol) { return fabsf(a - b) <= tol; }

int main(void)
{
    const tecla_sen0193_pulldown_t r47k = {47000U, 10270U, 8370U};
    const tecla_sen0193_pulldown_t sin_r = {0U, 10270U, 8370U};
    float v = 0.0f;

    /* Puntos medidos (sonda amarilla) con 47k: 1600 -> ~2726, 705 -> ~982. */
    assert(tecla_sen0193_voc_desde_medido(&r47k, 1600.0f, &v) && cerca(v, 2726.0f, 3.0f));
    assert(tecla_sen0193_voc_desde_medido(&r47k, 705.0f, &v) && cerca(v, 982.0f, 3.0f));
    assert(tecla_sen0193_voc_desde_medido(&r47k, 0.0f, &v) && v == 0.0f);

    /* Seco/mojado efectivos con 47k para la calibración 2740/990: ~1604/~710. */
    assert(tecla_sen0193_medido_desde_voc(&r47k, 2740.0f, &v) && cerca(v, 1604.0f, 3.0f));
    assert(tecla_sen0193_medido_desde_voc(&r47k, 990.0f, &v) && cerca(v, 710.0f, 3.0f));

    /* Ida y vuelta. */
    float medido = 0.0f;
    assert(tecla_sen0193_medido_desde_voc(&r47k, 1800.0f, &medido));
    assert(tecla_sen0193_voc_desde_medido(&r47k, medido, &v) && cerca(v, 1800.0f, 0.5f));

    /* Denominador <= 0: R - Vmed*b = 0 en Vmed = 47000/8.37 ~ 5615 mV. */
    assert(!tecla_sen0193_voc_desde_medido(&r47k, 5616.0f, &v));
    assert(!tecla_sen0193_voc_desde_medido(&r47k, 6000.0f, &v));
    assert(!tecla_sen0193_voc_desde_medido(&r47k, -1.0f, &v));
    assert(!tecla_sen0193_voc_desde_medido(NULL, 100.0f, &v));

    /* R = 0: sin cambios. */
    assert(tecla_sen0193_voc_desde_medido(&sin_r, 1234.5f, &v) && v == 1234.5f);
    assert(tecla_sen0193_medido_desde_voc(&sin_r, 1234.5f, &v) && v == 1234.5f);

    /* % sobre la Voc: 1600 mV medidos con 47k -> Voc ~2726 -> ~0.8 % con 2740/990. */
    float pct = -1.0f;
    assert(tecla_sen0193_voc_desde_medido(&r47k, 1600.0f, &v));
    assert(tecla_sen0193_porcentaje_validado(v, 2740U, 990U, 150U, true, true, &pct));
    assert(pct >= 0.0f && pct < 2.0f);
    assert(tecla_sen0193_voc_desde_medido(&r47k, 705.0f, &v));
    assert(tecla_sen0193_porcentaje_validado(v, 2740U, 990U, 150U, true, false, &pct) == false);
    assert(!tecla_sen0193_porcentaje_validado(v, 2740U, 990U, 150U, true, true, &pct)); /* 982 < 990 mojado */
    assert(tecla_sen0193_voc_desde_medido(&r47k, 710.0f, &v));
    assert(tecla_sen0193_porcentaje_validado(v, 2740U, 990U, 150U, true, true, &pct));
    assert(pct > 98.0f);

    puts("PASS sen0193_pulldown_compensation");
    return 0;
}
