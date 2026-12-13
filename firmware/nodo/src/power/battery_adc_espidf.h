#ifndef TECLA_BATTERY_ADC_ESP_IDF_H
#define TECLA_BATTERY_ADC_ESP_IDF_H

#include <stdint.h>

#include "esp_err.h"

typedef struct {
    uint16_t battery_millivolts;
    uint8_t percent_estimate;
    uint8_t valid_adc_samples;
} tecla_battery_reading_t;

esp_err_t tecla_battery_adc_init(void);
esp_err_t tecla_battery_adc_read(tecla_battery_reading_t *reading_out);

#endif
