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
    assert(tecla_sen0193_porcentaje_validado(v, 2740U, 990U, 150U, 0U, true, true, &pct));
    assert(pct >= 0.0f && pct < 2.0f);
    assert(tecla_sen0193_voc_desde_medido(&r47k, 705.0f, &v));
    assert(tecla_sen0193_porcentaje_validado(v, 2740U, 990U, 150U, 0U, true, false, &pct) == false);
    assert(!tecla_sen0193_porcentaje_validado(v, 2740U, 990U, 150U, 0U, true, true, &pct)); /* 982 < 990 mojado */
    assert(tecla_sen0193_voc_desde_medido(&r47k, 710.0f, &v));
    assert(tecla_sen0193_porcentaje_validado(v, 2740U, 990U, 150U, 0U, true, true, &pct));
    assert(pct > 98.0f);

    /* Umbrales ajustados (calibración sin R 2650/1000, seco +250, mojado -150). */
    const uint16_t SECO = 2650U, MOJADO = 1000U, M_SECO = 250U, M_MOJADO = 150U;
    /* 1585 medidos (casi seca) -> Voc ~2692 -> 0 % válida (zona muerta seca). */
    assert(tecla_sen0193_voc_desde_medido(&r47k, 1585.0f, &v) && cerca(v, 2692.0f, 3.0f));
    assert(tecla_sen0193_porcentaje_validado(v, SECO, MOJADO, M_SECO, M_MOJADO, true, true, &pct));
    assert(pct == 0.0f);
    /* 1489 medidos -> Voc ~2470 -> ~11 %. */
    assert(tecla_sen0193_voc_desde_medido(&r47k, 1489.0f, &v) && cerca(v, 2470.0f, 3.0f));
    assert(tecla_sen0193_porcentaje_validado(v, SECO, MOJADO, M_SECO, M_MOJADO, true, true, &pct));
    assert(cerca(pct, 11.0f, 0.5f));
    /* 696 medidos (en agua) -> Voc ~968 -> 100 % válida (zona muerta mojada). */
    assert(tecla_sen0193_voc_desde_medido(&r47k, 696.0f, &v) && cerca(v, 968.0f, 3.0f));
    assert(tecla_sen0193_porcentaje_validado(v, SECO, MOJADO, M_SECO, M_MOJADO, true, true, &pct));
    assert(pct == 100.0f);
    /* 600 medidos flotante -> Voc ~820 < 850 -> no es humedad (sin sonda). */
    assert(tecla_sen0193_voc_desde_medido(&r47k, 600.0f, &v) && cerca(v, 820.0f, 3.0f));
    assert(v < (float)MOJADO - (float)M_MOJADO);
    assert(!tecla_sen0193_porcentaje_validado(v, SECO, MOJADO, M_SECO, M_MOJADO, true, true, &pct));
    /* Más allá de seco + 250 sigue siendo inválida. */
    assert(!tecla_sen0193_porcentaje_validado(2901.0f, SECO, MOJADO, M_SECO, M_MOJADO, true, true, &pct));
    printf("casos: 1585->0%%, 1489->%.1f%%, 696->100%%, 600->sin sonda\n",
        (double)((2650.0f - 2470.0f) * 100.0f / 1650.0f));

    puts("PASS sen0193_pulldown_compensation");
    return 0;
}
