#include "battery_adc_espidf.h"

#include <stdbool.h>
#include <math.h>

#include "sdkconfig.h"
#include "esp_check.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_adc/adc_oneshot.h"

#include "battery_estimator.h"
#include "../sensors/promedio_lecturas.h"

#if defined(CONFIG_TECLA_NODE_BATTERY_DIVIDER_ENABLE) && \
    CONFIG_TECLA_NODE_BATTERY_DIVIDER_ENABLE

#if !defined(CONFIG_TECLA_NODE_BATTERY_ADC_CHANNEL) || \
    !defined(CONFIG_TECLA_NODE_BATTERY_DIVIDER_TOP_OHMS) || \
    !defined(CONFIG_TECLA_NODE_BATTERY_DIVIDER_BOTTOM_OHMS) || \
    !defined(CONFIG_TECLA_NODE_BATTERY_EMPTY_MV) || \
    !defined(CONFIG_TECLA_NODE_BATTERY_FULL_MV)
#error "Configure el ADC y el divisor de batería en menuconfig"
#endif

#if defined(CONFIG_TECLA_NODE_BATTERY_DIVIDER_ENABLE) && \
    CONFIG_TECLA_NODE_BATTERY_DIVIDER_ENABLE && \
    CONFIG_TECLA_NODE_BATTERY_FULL_MV <= CONFIG_TECLA_NODE_BATTERY_EMPTY_MV
#error "El voltaje de batería al 100 por ciento debe ser mayor que el de 0 por ciento"
#endif

#ifndef CONFIG_TECLA_NODE_BATTERY_ADC_SAMPLE_COUNT
#define CONFIG_TECLA_NODE_BATTERY_ADC_SAMPLE_COUNT 16
#endif

#if CONFIG_TECLA_NODE_BATTERY_ADC_SAMPLE_COUNT < 4 || \
    CONFIG_TECLA_NODE_BATTERY_ADC_SAMPLE_COUNT > 64
#error "La cantidad de conversiones ADC de batería debe estar entre 4 y 64"
#endif

// El promedio se calcula en este despertar; las conversiones no se guardan.
#define TECLA_BATTERY_ADC_SAMPLES CONFIG_TECLA_NODE_BATTERY_ADC_SAMPLE_COUNT
#define TECLA_BATTERY_ADC_MIN_VALID_SAMPLES 4U

static adc_oneshot_unit_handle_t s_adc_handle;
static adc_cali_handle_t s_calibration_handle;
static bool s_initialized;

esp_err_t tecla_battery_adc_init(void)
{
    if (s_initialized) return ESP_OK;

    const adc_oneshot_unit_init_cfg_t unit_config = {
        .unit_id = ADC_UNIT_1,
        .ulp_mode = ADC_ULP_MODE_DISABLE,
    };
    ESP_RETURN_ON_ERROR(adc_oneshot_new_unit(&unit_config, &s_adc_handle),
                        "battery_adc", "No se pudo inicializar ADC1");

    const adc_oneshot_chan_cfg_t channel_config = {
        .atten = ADC_ATTEN_DB_12,
        .bitwidth = ADC_BITWIDTH_DEFAULT,
    };
    esp_err_t error = adc_oneshot_config_channel(s_adc_handle,
        (adc_channel_t)CONFIG_TECLA_NODE_BATTERY_ADC_CHANNEL, &channel_config);
    if (error != ESP_OK) return error;

#if defined(CONFIG_IDF_TARGET_ESP32C3)
    const adc_cali_curve_fitting_config_t calibration_config = {
        .unit_id = ADC_UNIT_1,
        .chan = (adc_channel_t)CONFIG_TECLA_NODE_BATTERY_ADC_CHANNEL,
        .atten = ADC_ATTEN_DB_12,
        .bitwidth = ADC_BITWIDTH_DEFAULT,
    };
    error = adc_cali_create_scheme_curve_fitting(&calibration_config,
                                                 &s_calibration_handle);
#elif defined(CONFIG_IDF_TARGET_ESP32)
    const adc_cali_line_fitting_config_t calibration_config = {
        .unit_id = ADC_UNIT_1,
        .atten = ADC_ATTEN_DB_12,
        .bitwidth = ADC_BITWIDTH_DEFAULT,
        .default_vref = 1100,
    };
    error = adc_cali_create_scheme_line_fitting(&calibration_config,
                                                 &s_calibration_handle);
#else
    error = ESP_ERR_NOT_SUPPORTED;
#endif
    if (error != ESP_OK) return error;
    s_initialized = true;
    return ESP_OK;
}

esp_err_t tecla_battery_adc_read(tecla_battery_reading_t *reading_out)
{
    if (reading_out == 0) return ESP_ERR_INVALID_ARG;
    reading_out->battery_millivolts = UINT16_MAX;
    reading_out->percent_estimate = UINT8_MAX;
    reading_out->valid_adc_samples = 0U;
    if (!s_initialized) return ESP_ERR_INVALID_STATE;

    float adc_samples[TECLA_BATTERY_ADC_SAMPLES] = {0.0f};
    size_t valid_samples = 0U;
    esp_err_t last_sample_error = ESP_OK;
    for (uint8_t i = 0U; i < TECLA_BATTERY_ADC_SAMPLES; ++i) {
        int raw = 0;
        esp_err_t error = adc_oneshot_read(s_adc_handle,
            (adc_channel_t)CONFIG_TECLA_NODE_BATTERY_ADC_CHANNEL, &raw);
        if (error != ESP_OK) {
            last_sample_error = error;
            continue;
        }
        if (raw < 0) {
            last_sample_error = ESP_ERR_INVALID_RESPONSE;
            continue;
        }
        int sample_millivolts = 0;
        error = adc_cali_raw_to_voltage(s_calibration_handle, raw,
            &sample_millivolts);
        if (error != ESP_OK) {
            last_sample_error = error;
            continue;
        }
        if (sample_millivolts < 0 || sample_millivolts >= UINT16_MAX) {
            last_sample_error = ESP_ERR_INVALID_RESPONSE;
            continue;
        }
        adc_samples[valid_samples++] = (float)sample_millivolts;
    }

    if (valid_samples < TECLA_BATTERY_ADC_MIN_VALID_SAMPLES)
        return last_sample_error == ESP_OK ? ESP_ERR_INVALID_RESPONSE : last_sample_error;

    float adc_average_mv = 0.0f;
    if (!tecla_promedio_lecturas_recortado(adc_samples, valid_samples,
                                            &adc_average_mv) ||
        !isfinite(adc_average_mv) || adc_average_mv < 0.0f ||
        adc_average_mv >= UINT16_MAX)
        return ESP_ERR_INVALID_RESPONSE;
    const uint16_t adc_millivolts = (uint16_t)lroundf(adc_average_mv);

    uint16_t battery_mv = 0U;
    const tecla_battery_estimate_status_t voltage_status =
        tecla_battery_reconstruct_voltage_mv((uint16_t)adc_millivolts,
            CONFIG_TECLA_NODE_BATTERY_DIVIDER_TOP_OHMS,
            CONFIG_TECLA_NODE_BATTERY_DIVIDER_BOTTOM_OHMS, &battery_mv);
    if (voltage_status != TECLA_BATTERY_ESTIMATE_OK)
        return ESP_ERR_INVALID_RESPONSE;

    reading_out->battery_millivolts = battery_mv;
    reading_out->valid_adc_samples = (uint8_t)valid_samples;
    if (!tecla_battery_wire_voltage_valid(battery_mv))
        return ESP_OK;
    uint8_t percent = UINT8_MAX;
    const tecla_battery_estimate_status_t estimate = tecla_battery_estimate_percent(
        battery_mv, CONFIG_TECLA_NODE_BATTERY_EMPTY_MV,
        CONFIG_TECLA_NODE_BATTERY_FULL_MV, &percent);
    if (estimate != TECLA_BATTERY_ESTIMATE_OK) return ESP_ERR_INVALID_ARG;
    reading_out->battery_millivolts = battery_mv;
    reading_out->percent_estimate = percent;
    return ESP_OK;
}

#endif
