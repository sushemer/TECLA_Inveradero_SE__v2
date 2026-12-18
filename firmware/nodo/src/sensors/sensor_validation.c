#include "sensor_validation.h"

#include <math.h>
#include <stddef.h>

#include "soil_moisture_estimator.h"

bool tecla_medicion_es_plausible(uint8_t tipo_valor, float valor)
{
    if (!isfinite(valor)) return false;
    switch (tipo_valor) {
    case TECLA_TIPO_VALOR_TEMPERATURA:
        return valor >= -40.0f && valor <= 80.0f;
    case TECLA_TIPO_VALOR_HUMEDAD:
        return valor >= 0.0f && valor <= 100.0f;
    case TECLA_TIPO_VALOR_HUMEDAD_SUELO:
        return valor >= 0.0f && valor <= 100.0f;
    case TECLA_TIPO_VALOR_LUZ:
        /* VEML7700 range/saturation depends on gain and integration settings. */
        return valor >= 0.0f;
    case TECLA_SENSOR_VALUE_ANALOG_MILLIVOLTS:
        /* ADS1115 PGA is configured for +/-4.096 V; the single-ended sensor
         * output must still remain within the ADC supply rails in hardware. */
        return valor >= 0.0f && valor < 4096.0f;
    default:
        /* Soil/other types need a calibrated sensor-specific contract. */
        return false;
    }
}

bool tecla_sen0193_porcentaje_validado(float median_millivolts,
    uint16_t dry_millivolts, uint16_t wet_millivolts,
    uint16_t dry_margin_millivolts, uint16_t wet_margin_millivolts,
    bool presence_validated, bool stable_analog_signal, float *percent)
{
    if (percent == NULL || !presence_validated || !stable_analog_signal ||
        dry_millivolts <= wet_millivolts || wet_millivolts == 0U) {
        return false;
    }
    if (!tecla_medicion_es_plausible(TECLA_SENSOR_VALUE_ANALOG_MILLIVOLTS,
            median_millivolts)) {
        return false;
    }

    // No aceptamos valores por debajo del margen mojado ni por encima del margen
    // seco. Dentro de los márgenes el estimador recorta a 0 % o 100 %.
    if (median_millivolts < (float)wet_millivolts - (float)wet_margin_millivolts ||
        median_millivolts > (float)dry_millivolts +
            (float)dry_margin_millivolts) {
        return false;
    }

    float estimate = 0.0f;
    if (!tecla_soil_moisture_estimate_percent(median_millivolts,
            dry_millivolts, wet_millivolts, &estimate) ||
        !tecla_medicion_es_plausible(TECLA_TIPO_VALOR_HUMEDAD_SUELO,
            estimate)) {
        return false;
    }

    *percent = estimate;
    return true;
}
