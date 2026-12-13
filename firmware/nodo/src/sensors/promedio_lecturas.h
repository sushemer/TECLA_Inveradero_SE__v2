#ifndef TECLA_PROMEDIO_LECTURAS_H
#define TECLA_PROMEDIO_LECTURAS_H

#include <stdbool.h>
#include <stddef.h>

// Promedia valores finitos; con tres o más elimina un extremo por cada lado.
bool tecla_promedio_lecturas_recortado(
    const float *lecturas, size_t cantidad, float *promedio_out);

#endif
