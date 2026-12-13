#include "lectura_dispositivos.h"

#include <stdint.h>
#include <stdbool.h>
#include <inttypes.h>
#include "driver/gpio.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_log.h"
#include "bus_i2c.h"
#include "lectura_ads1115.h"
#include "lectura_dht22.h"
#include "lectura_veml7700.h"

static const char *ETIQUETA = "lectura_dispositivos";
#define SEN0193_UMBRAL_POSIBLE_DESCONEXION_MV 600U
static adc_oneshot_unit_handle_t s_adc_bateria;
static adc_cali_handle_t s_calibracion_adc_bateria;
static adc_channel_t s_canal_adc_bateria;
static bool s_adc_bateria_calibrado;

static esp_err_t divisor_bateria_iniciar(const prueba_cargas_config_t *cargas)
{
    adc_unit_t unidad;
    esp_err_t resultado = adc_oneshot_io_to_channel(
        (gpio_num_t)cargas->gpio_adc_bateria, &unidad, &s_canal_adc_bateria);
    if (resultado != ESP_OK) {
        ESP_LOGE(ETIQUETA, "GPIO%d no corresponde a una entrada ADC disponible: %s",
                 cargas->gpio_adc_bateria, esp_err_to_name(resultado));
        return resultado;
    }
    if (unidad != ADC_UNIT_1) {
        ESP_LOGE(ETIQUETA, "GPIO%d está en ADC2; el divisor requiere ADC1",
                 cargas->gpio_adc_bateria);
        return ESP_ERR_NOT_SUPPORTED;
    }

    const adc_oneshot_unit_init_cfg_t unidad_config = {
        .unit_id = unidad,
        .ulp_mode = ADC_ULP_MODE_DISABLE,
    };
    resultado = adc_oneshot_new_unit(&unidad_config, &s_adc_bateria);
    if (resultado != ESP_OK) return resultado;

    const adc_oneshot_chan_cfg_t canal_config = {
        .atten = ADC_ATTEN_DB_12,
        .bitwidth = ADC_BITWIDTH_DEFAULT,
    };
    resultado = adc_oneshot_config_channel(s_adc_bateria, s_canal_adc_bateria,
                                           &canal_config);
    if (resultado != ESP_OK) return resultado;

#if CONFIG_IDF_TARGET_ESP32 && ADC_CALI_SCHEME_LINE_FITTING_SUPPORTED
    const adc_cali_line_fitting_config_t calibracion_config = {
        .unit_id = unidad,
        .atten = ADC_ATTEN_DB_12,
        .bitwidth = ADC_BITWIDTH_DEFAULT,
        .default_vref = 1100,
    };
    resultado = adc_cali_create_scheme_line_fitting(&calibracion_config,
                                                    &s_calibracion_adc_bateria);
    s_adc_bateria_calibrado = (resultado == ESP_OK);
#elif CONFIG_IDF_TARGET_ESP32C3 && ADC_CALI_SCHEME_CURVE_FITTING_SUPPORTED
    const adc_cali_curve_fitting_config_t calibracion_config = {
        .unit_id = unidad,
        .chan = s_canal_adc_bateria,
        .atten = ADC_ATTEN_DB_12,
        .bitwidth = ADC_BITWIDTH_DEFAULT,
    };
    resultado = adc_cali_create_scheme_curve_fitting(&calibracion_config,
                                                    &s_calibracion_adc_bateria);
    s_adc_bateria_calibrado = (resultado == ESP_OK);
#else
    resultado = ESP_ERR_NOT_SUPPORTED;
    s_adc_bateria_calibrado = false;
#endif

    if (!s_adc_bateria_calibrado) {
        ESP_LOGW(ETIQUETA, "Calibración ADC no disponible (%s); se imprimirán lecturas raw",
                 esp_err_to_name(resultado));
    }
    return ESP_OK;
}

static void divisor_bateria_leer(const prueba_cargas_config_t *cargas, bool informar)
{
    enum { VALIDACIONES_ADC_BATERIA = 6 };
    enum { MUESTRAS_POR_VALIDACION_ADC = 4 };
    enum { VALIDACIONES_ADC_MINIMAS = 5 };
    enum { ADC_BATERIA_RAW_SATURADO = 4090 };
    int32_t suma_promedios_raw = 0;
    int raw_minimo = ADC_BATERIA_RAW_SATURADO;
    int raw_maximo = 0;
    unsigned validaciones_validas = 0U;
    for (unsigned validacion = 0U; validacion < VALIDACIONES_ADC_BATERIA; ++validacion) {
        int32_t suma_raw = 0;
        bool validacion_completa = true;
        for (unsigned muestra = 0U; muestra < MUESTRAS_POR_VALIDACION_ADC; ++muestra) {
            int raw = 0;
            const esp_err_t resultado = adc_oneshot_read(s_adc_bateria,
                                                         s_canal_adc_bateria, &raw);
            if (resultado != ESP_OK) {
                validacion_completa = false;
                if (informar) {
                    ESP_LOGW(ETIQUETA,
                             "Falló muestra ADC %u/%u en GPIO%d (%s)",
                             muestra + 1U, MUESTRAS_POR_VALIDACION_ADC,
                             cargas->gpio_adc_bateria, esp_err_to_name(resultado));
                }
                break;
            }
            if (raw <= 0 || raw >= ADC_BATERIA_RAW_SATURADO) {
                validacion_completa = false;
                break;
            }
            suma_raw += raw;
        }
        if (!validacion_completa) continue;

        const int raw_promedio_validacion =
            (int)((suma_raw + (MUESTRAS_POR_VALIDACION_ADC / 2U)) /
                  MUESTRAS_POR_VALIDACION_ADC);
        if (raw_promedio_validacion <= 0 ||
            raw_promedio_validacion >= ADC_BATERIA_RAW_SATURADO) {
            continue;
        }
        suma_promedios_raw += raw_promedio_validacion;
        if (raw_promedio_validacion < raw_minimo) raw_minimo = raw_promedio_validacion;
        if (raw_promedio_validacion > raw_maximo) raw_maximo = raw_promedio_validacion;
        ++validaciones_validas;
    }

    if (validaciones_validas < VALIDACIONES_ADC_MINIMAS) {
        if (informar) {
            if (validaciones_validas > 0U) {
                ESP_LOGW(ETIQUETA,
                         "Lectura no confiable: ADC GPIO%d validaciones válidas=%u/%u, raw válido=%d..%d; no se estima el voltaje de batería.",
                         cargas->gpio_adc_bateria, validaciones_validas,
                         (unsigned)VALIDACIONES_ADC_BATERIA, raw_minimo, raw_maximo);
            } else {
                ESP_LOGW(ETIQUETA,
                         "Lectura inválida: ADC GPIO%d sin cuentas válidas (%u/%u validaciones); no se estima el voltaje de batería.",
                         cargas->gpio_adc_bateria, validaciones_validas,
                         (unsigned)VALIDACIONES_ADC_BATERIA);
            }
        }
        return;
    }

    const int raw_promedio = (int)((suma_promedios_raw + (validaciones_validas / 2U)) /
                                   validaciones_validas);
    if (!s_adc_bateria_calibrado) {
        if (informar) {
            ESP_LOGI(ETIQUETA, "Divisor GPIO%d raw_promedio=%d (%u/%u validaciones), raw=%d..%d; voltajes no calculados sin calibración ADC",
                     cargas->gpio_adc_bateria, raw_promedio, validaciones_validas,
                     (unsigned)VALIDACIONES_ADC_BATERIA, raw_minimo, raw_maximo);
        }
        return;
    }

    int adc_milivoltios = 0;
    const esp_err_t resultado = adc_cali_raw_to_voltage(s_calibracion_adc_bateria,
                                                        raw_promedio,
                                                        &adc_milivoltios);
    if (resultado != ESP_OK) {
        if (informar) ESP_LOGW(ETIQUETA, "No se pudo convertir la lectura ADC: %s",
                               esp_err_to_name(resultado));
        return;
    }

    const float voltaje_adc = (float)adc_milivoltios / 1000.0f;
    const float relacion = (float)(cargas->divisor_r1_ohm + cargas->divisor_r2_ohm) /
                           (float)cargas->divisor_r2_ohm;
    const float bateria_estimada = voltaje_adc * relacion;
    if (bateria_estimada * 1000.0f > (float)cargas->divisor_bateria_vmax_mv) {
        if (informar) {
            ESP_LOGW(ETIQUETA,
                     "Lectura del divisor descartada: GPIO%d raw=%d, Vadc=%.3f V implica Vbatería=%.3f V, mayor al máximo configurado de %" PRIu32 " mV. Revise tierra común, punto medio y resistencias; el pin podría estar flotante.",
                     cargas->gpio_adc_bateria, raw_promedio, voltaje_adc,
                     bateria_estimada, cargas->divisor_bateria_vmax_mv);
        }
        return;
    }
    if (informar) {
        ESP_LOGI(ETIQUETA,
                     "Divisor GPIO%d raw_promedio=%d (%u/%u validaciones), raw=%d..%d, Vadc=%.3f V, Vbatería estimada=%.3f V (R1=%" PRIu32 " Ω, R2=%" PRIu32 " Ω)",
                 cargas->gpio_adc_bateria, raw_promedio, validaciones_validas,
                 (unsigned)VALIDACIONES_ADC_BATERIA, raw_minimo, raw_maximo,
                 voltaje_adc, bateria_estimada,
                 cargas->divisor_r1_ohm, cargas->divisor_r2_ohm);
    }
}

void lectura_dispositivos_mostrar(const prueba_cargas_config_t *cargas)
{
    if (cargas == NULL) return;

    ESP_LOGI(ETIQUETA, "Cargas conectadas (0=no, 1=sí):");
    ESP_LOGI(ETIQUETA, "DHT22=%u VEML7700=%u ADS1115=%u",
             (unsigned)cargas->dht22, (unsigned)cargas->veml7700,
             (unsigned)cargas->ads1115);
    ESP_LOGI(ETIQUETA, "SEN0193_1=%u SEN0193_2=%u SEN0193_3=%u SEN0193_4=%u",
             (unsigned)cargas->sen0193[0], (unsigned)cargas->sen0193[1],
             (unsigned)cargas->sen0193[2], (unsigned)cargas->sen0193[3]);
    ESP_LOGI(ETIQUETA, "Divisor de batería ADC=%u GPIO%d R1=%" PRIu32 " Ω R2=%" PRIu32 " Ω",
             (unsigned)cargas->divisor_bateria, cargas->gpio_adc_bateria,
             cargas->divisor_r1_ohm, cargas->divisor_r2_ohm);
    ESP_LOGI(ETIQUETA, "Divisor y TPS63020: permanecen conectados según el montaje físico; "
             "su consumo queda incluido en la corriente total medida.");
}

esp_err_t lectura_dispositivos_iniciar(const prueba_cargas_config_t *cargas)
{
    if (cargas == NULL) return ESP_ERR_INVALID_ARG;

    if (cargas->divisor_bateria) {
        const esp_err_t resultado = divisor_bateria_iniciar(cargas);
        if (resultado != ESP_OK) return resultado;
    }

    if (cargas->dht22) {
        esp_err_t resultado = lectura_dht22_iniciar();
        if (resultado != ESP_OK) return resultado;
    }
    if (cargas->veml7700 || cargas->ads1115) {
        return bus_i2c_iniciar();
    }
    return ESP_OK;
}

void lectura_dispositivos_leer(const prueba_cargas_config_t *cargas, bool informar)
{
    if (cargas == NULL) return;

    if (cargas->dht22) {
        float temperatura, humedad;
        esp_err_t resultado = lectura_dht22_obtener(&temperatura, &humedad);
        if (resultado == ESP_OK && informar) {
            ESP_LOGI(ETIQUETA, "DHT22: temperatura=%.1f C, humedad=%.1f %%", temperatura, humedad);
        } else if (resultado != ESP_OK && informar) {
            ESP_LOGW(ETIQUETA, "No se pudo leer el DHT22 (error %s)", esp_err_to_name(resultado));
        }
    }

    if (cargas->veml7700) {
        float lux;
        esp_err_t resultado = lectura_veml7700_obtener(&lux);
        if (resultado == ESP_OK && informar) {
            ESP_LOGI(ETIQUETA, "VEML7700: %.2f lux", lux);
        } else if (resultado != ESP_OK && informar) {
            ESP_LOGW(ETIQUETA, "No se pudo leer el VEML7700 (error %s)",
                     esp_err_to_name(resultado));
        }
    }

    if (cargas->ads1115) {
        for (uint8_t canal = 0; canal < CANALES_ADS1115; canal++) {
            if (!cargas->sen0193[canal]) continue;
            int16_t lectura;
            esp_err_t resultado = lectura_ads1115_obtener(canal, &lectura);
            if (resultado == ESP_OK && informar) {
                uint16_t milivoltios = 0U;
                resultado = lectura_ads1115_a_milivoltios(lectura, &milivoltios);
                if (resultado == ESP_OK) {
                    if (milivoltios < SEN0193_UMBRAL_POSIBLE_DESCONEXION_MV) {
                        ESP_LOGW(ETIQUETA,
                                 "SEN0193_%u / ADS1115 A%u: ADC=%d, %u mV (<%u mV); señal baja, posible desconexión. Diagnóstico provisional: requiere 1 MΩ entre A%u y GND.",
                                 (unsigned)(canal + 1), (unsigned)canal, (int)lectura,
                                 (unsigned)milivoltios,
                                 (unsigned)SEN0193_UMBRAL_POSIBLE_DESCONEXION_MV,
                                 (unsigned)canal);
                    } else {
                        ESP_LOGI(ETIQUETA, "SEN0193_%u / ADS1115 A%u: ADC=%d, %u mV",
                                 (unsigned)(canal + 1), (unsigned)canal, (int)lectura,
                                 (unsigned)milivoltios);
                    }
                }
            }
            if (resultado != ESP_OK && informar) {
                ESP_LOGW(ETIQUETA, "No se pudo leer ADS1115 A%u (error %s)",
                         (unsigned)canal, esp_err_to_name(resultado));
            }
        }
    } else {
        for (uint8_t canal = 0; canal < CANALES_ADS1115; canal++) {
            if (cargas->sen0193[canal] && informar) {
                ESP_LOGW(ETIQUETA, "SEN0193_%u está marcado, pero falta activar ADS1115",
                         (unsigned)(canal + 1));
            }
        }
    }

    if (cargas->divisor_bateria) {
        divisor_bateria_leer(cargas, informar);
    }
}
