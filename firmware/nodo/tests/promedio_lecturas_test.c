#include <assert.h>
#include <math.h>
#include <stdio.h>

#include "promedio_lecturas.h"

int main(void)
{
    float promedio = -1.0f;
    const float una[] = {42.0f};
    assert(tecla_promedio_lecturas_recortado(una, 1U, &promedio));
    assert(fabsf(promedio - 42.0f) < 0.001f);

    const float dos[] = {20.0f, 40.0f};
    assert(tecla_promedio_lecturas_recortado(dos, 2U, &promedio));
    assert(fabsf(promedio - 30.0f) < 0.001f);

    const float tres[] = {10.0f, 100.0f, 30.0f};
    assert(tecla_promedio_lecturas_recortado(tres, 3U, &promedio));
    assert(fabsf(promedio - 30.0f) < 0.001f);

    const float cinco[] = {100.0f, 110.0f, 120.0f, 130.0f, 10000.0f};
    assert(tecla_promedio_lecturas_recortado(cinco, 5U, &promedio));
    assert(fabsf(promedio - 120.0f) < 0.001f);

    const float con_invalida[] = {NAN, 200.0f, 400.0f, INFINITY};
    assert(tecla_promedio_lecturas_recortado(con_invalida, 4U, &promedio));
    assert(fabsf(promedio - 300.0f) < 0.001f);
    assert(!tecla_promedio_lecturas_recortado(con_invalida, 4U, NULL));
    assert(!tecla_promedio_lecturas_recortado(NULL, 1U, &promedio));
    assert(!tecla_promedio_lecturas_recortado(con_invalida, 0U, &promedio));

    puts("PASS: media simple con 1-2 lecturas y media recortada desde 3");
    return 0;
}
