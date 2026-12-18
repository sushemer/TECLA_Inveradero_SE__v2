#include "sen0193_pulldown.h"

#include <math.h>
#include <stddef.h>

bool tecla_sen0193_voc_desde_medido(const tecla_sen0193_pulldown_t *modelo,
    float medido_mv, float *voc_mv)
{
    if (modelo == NULL || voc_mv == NULL || !isfinite(medido_mv) || medido_mv < 0.0f)
        return false;
    if (modelo->pulldown_ohms == 0U) {
        *voc_mv = medido_mv;
        return true;
    }
    const float r = (float)modelo->pulldown_ohms;
    const float b = (float)modelo->rs_slope_milliohm_per_mv / 1000.0f;
    const float denominador = r - medido_mv * b;
    if (!(denominador > 0.0f)) return false;
    const float voc = medido_mv * (r + (float)modelo->rs_base_ohms) / denominador;
    if (!isfinite(voc)) return false;
    *voc_mv = voc;
    return true;
}

bool tecla_sen0193_medido_desde_voc(const tecla_sen0193_pulldown_t *modelo,
    float voc_mv, float *medido_mv)
{
    if (modelo == NULL || medido_mv == NULL || !isfinite(voc_mv) || voc_mv < 0.0f)
        return false;
    if (modelo->pulldown_ohms == 0U) {
        *medido_mv = voc_mv;
        return true;
    }
    const float r = (float)modelo->pulldown_ohms;
    const float rs = (float)modelo->rs_base_ohms +
        voc_mv * (float)modelo->rs_slope_milliohm_per_mv / 1000.0f;
    *medido_mv = voc_mv * r / (r + rs);
    return true;
}
