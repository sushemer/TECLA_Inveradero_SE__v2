#ifndef TECLA_ADS1115_H
#define TECLA_ADS1115_H

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"
#include "ads1115_conversion.h"

#define TECLA_ADS1115_CHANNEL_COUNT 4U
#define TECLA_ADS1115_MAX_SAMPLES 16U

typedef struct {
    uint8_t channel;
    uint8_t requested_count;
    uint8_t sample_count;
    bool mux_change_discarded;
    int16_t raw_counts[TECLA_ADS1115_MAX_SAMPLES];
    float millivolts[TECLA_ADS1115_MAX_SAMPLES];
    float minimum_millivolts;
    float maximum_millivolts;
    float median_millivolts;
    float range_millivolts;
} tecla_ads1115_sample_set_t;

esp_err_t tecla_ads1115_iniciar(void);
esp_err_t tecla_ads1115_leer_millivolts(uint8_t channel, float *millivolts_out);
esp_err_t tecla_ads1115_leer_muestras(uint8_t channel, uint8_t sample_count,
    tecla_ads1115_sample_set_t *sample_set_out);

#endif
