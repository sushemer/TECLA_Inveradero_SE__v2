#include "promedio_lecturas.h"

#include <float.h>
#include <math.h>

bool tecla_promedio_lecturas_recortado(
    const float *lecturas, size_t cantidad, float *promedio_out)
{
    if (lecturas == NULL || cantidad == 0U || promedio_out == NULL)
        return false;

    double suma = 0.0;
    float minimo = FLT_MAX;
    float maximo = -FLT_MAX;
    size_t validas = 0U;
    for (size_t indice = 0U; indice < cantidad; ++indice) {
        const float valor = lecturas[indice];
        if (!isfinite(valor)) continue;
        suma += (double)valor;
        if (valor < minimo) minimo = valor;
        if (valor > maximo) maximo = valor;
        ++validas;
    }
    if (validas == 0U) return false;

    if (validas >= 3U) {
        suma -= (double)minimo + (double)maximo;
        validas -= 2U;
    }
    const double resultado = suma / (double)validas;
    if (!isfinite(resultado)) return false;
    *promedio_out = (float)resultado;
    return isfinite(*promedio_out);
}
