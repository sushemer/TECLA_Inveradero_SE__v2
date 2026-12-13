#include "ads1115.h"

#include <stddef.h>

#include "driver/i2c.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "../configuracion/configuracion_sensores.h"

#define ADS1115_I2C_HZ 100000U
#define ADS1115_I2C_TIMEOUT_MS 30U
#define ADS1115_REG_CONVERSION 0x00U
#define ADS1115_REG_CONFIG 0x01U
#define ADS1115_CONFIG_OS_START 0x8000U
#define ADS1115_CONFIG_PGA_4096 0x0200U
#define ADS1115_CONFIG_SINGLE_SHOT 0x0100U
#define ADS1115_CONFIG_RATE_128_SPS 0x0080U
#define ADS1115_CONFIG_DISABLE_COMPARATOR 0x0003U
#define ADS1115_CONVERSION_POLL_MS 10U
#define ADS1115_CONVERSION_MAX_POLLS 6U

static bool s_i2c_initialized;
static bool s_last_channel_valid;
static uint8_t s_last_channel;

static esp_err_t write_register(uint8_t reg, uint16_t value)
{
    const uint8_t bytes[] = {reg, (uint8_t)(value >> 8), (uint8_t)value};
    return i2c_master_write_to_device(I2C_NUM_0, TECLA_DIRECCION_ADS1115,
        bytes, sizeof(bytes), pdMS_TO_TICKS(ADS1115_I2C_TIMEOUT_MS));
}

static esp_err_t read_register(uint8_t reg, uint16_t *value_out)
{
    if (value_out == NULL) return ESP_ERR_INVALID_ARG;
    uint8_t bytes[2] = {0U, 0U};
    const esp_err_t result = i2c_master_write_read_device(
        I2C_NUM_0, TECLA_DIRECCION_ADS1115, &reg, sizeof(reg), bytes,
        sizeof(bytes), pdMS_TO_TICKS(ADS1115_I2C_TIMEOUT_MS));
    if (result != ESP_OK) return result;
    *value_out = (uint16_t)(((uint16_t)bytes[0] << 8) | bytes[1]);
    return ESP_OK;
}

esp_err_t tecla_ads1115_iniciar(void)
{
    if (s_i2c_initialized) return ESP_OK;
    const i2c_config_t config = {
        .mode = I2C_MODE_MASTER,
        .sda_io_num = TECLA_GPIO_I2C_SDA,
        .scl_io_num = TECLA_GPIO_I2C_SCL,
        .sda_pullup_en = GPIO_PULLUP_ENABLE,
        .scl_pullup_en = GPIO_PULLUP_ENABLE,
        .master.clk_speed = ADS1115_I2C_HZ,
    };
    esp_err_t result = i2c_param_config(I2C_NUM_0, &config);
    if (result != ESP_OK && result != ESP_ERR_INVALID_STATE) return result;
    result = i2c_driver_install(I2C_NUM_0, I2C_MODE_MASTER, 0U, 0U, 0U);
    if (result != ESP_OK && result != ESP_ERR_INVALID_STATE) return result;
    s_i2c_initialized = true;
    s_last_channel_valid = false;
    return ESP_OK;
}

static esp_err_t read_conversion(uint8_t channel, int16_t *raw_out)
{
    if (channel >= TECLA_ADS1115_CHANNEL_COUNT || raw_out == NULL)
        return ESP_ERR_INVALID_ARG;
    if (!s_i2c_initialized) return ESP_ERR_INVALID_STATE;

    /* MUX 100..111 selects AIN0..AIN3 against GND. The 4.096 V PGA scale
     * improves resolution; the physical input must still stay within VDD. */
    const uint16_t mux = (uint16_t)(0x4000U + ((uint16_t)channel << 12));
    const uint16_t config = ADS1115_CONFIG_OS_START | mux |
        ADS1115_CONFIG_PGA_4096 | ADS1115_CONFIG_SINGLE_SHOT |
        ADS1115_CONFIG_RATE_128_SPS | ADS1115_CONFIG_DISABLE_COMPARATOR;
    esp_err_t result = write_register(ADS1115_REG_CONFIG, config);
    if (result != ESP_OK) return result;

    bool ready = false;
    for (uint8_t poll = 0U; poll < ADS1115_CONVERSION_MAX_POLLS; ++poll) {
        uint16_t current_config = 0U;
        result = read_register(ADS1115_REG_CONFIG, &current_config);
        if (result != ESP_OK) return result;
        if ((current_config & ADS1115_CONFIG_OS_START) != 0U) {
            ready = true;
            break;
        }
        if (poll + 1U < ADS1115_CONVERSION_MAX_POLLS)
            vTaskDelay(pdMS_TO_TICKS(ADS1115_CONVERSION_POLL_MS));
    }
    if (!ready) return ESP_ERR_TIMEOUT;

    uint16_t conversion = 0U;
    result = read_register(ADS1115_REG_CONVERSION, &conversion);
    if (result != ESP_OK) return result;
    *raw_out = (int16_t)conversion;
    float checked_millivolts = 0.0f;
    return tecla_ads1115_raw_a_millivolts(*raw_out, &checked_millivolts)
        ? ESP_OK : ESP_ERR_INVALID_RESPONSE;
}

static void sort_samples(float values[TECLA_ADS1115_MAX_SAMPLES], uint8_t count)
{
    for (uint8_t i = 1U; i < count; ++i) {
        const float value = values[i];
        uint8_t j = i;
        while (j > 0U && values[j - 1U] > value) {
            values[j] = values[j - 1U];
            --j;
        }
        values[j] = value;
    }
}

esp_err_t tecla_ads1115_leer_muestras(uint8_t channel, uint8_t sample_count,
    tecla_ads1115_sample_set_t *sample_set_out)
{
    if (channel >= TECLA_ADS1115_CHANNEL_COUNT || sample_set_out == NULL ||
        sample_count < 3U || sample_count > TECLA_ADS1115_MAX_SAMPLES)
        return ESP_ERR_INVALID_ARG;
    if (!s_i2c_initialized) return ESP_ERR_INVALID_STATE;

    *sample_set_out = (tecla_ads1115_sample_set_t){
        .channel = channel,
        .requested_count = sample_count,
    };
    if (!s_last_channel_valid || s_last_channel != channel) {
        int16_t discarded_raw = 0;
        const esp_err_t discard_err = read_conversion(channel, &discarded_raw);
        if (discard_err != ESP_OK) {
            s_last_channel_valid = false;
            return discard_err;
        }
        s_last_channel = channel;
        s_last_channel_valid = true;
        sample_set_out->mux_change_discarded = true;
    }

    float sorted[TECLA_ADS1115_MAX_SAMPLES] = {0.0f};
    for (uint8_t i = 0U; i < sample_count; ++i) {
        int16_t raw = 0;
        const esp_err_t read_err = read_conversion(channel, &raw);
        if (read_err != ESP_OK) {
            s_last_channel_valid = false;
            return read_err;
        }
        float millivolts = 0.0f;
        if (!tecla_ads1115_raw_a_millivolts(raw, &millivolts)) {
            s_last_channel_valid = false;
            return ESP_ERR_INVALID_RESPONSE;
        }
        sample_set_out->raw_counts[i] = raw;
        sample_set_out->millivolts[i] = millivolts;
        sample_set_out->sample_count++;
        sorted[i] = millivolts;
    }

    sort_samples(sorted, sample_count);
    sample_set_out->minimum_millivolts = sorted[0];
    sample_set_out->maximum_millivolts = sorted[sample_count - 1U];
    sample_set_out->range_millivolts =
        sample_set_out->maximum_millivolts - sample_set_out->minimum_millivolts;
    if ((sample_count & 1U) != 0U) {
        sample_set_out->median_millivolts = sorted[sample_count / 2U];
    } else {
        sample_set_out->median_millivolts =
            (sorted[(sample_count / 2U) - 1U] + sorted[sample_count / 2U]) * 0.5f;
    }
    return ESP_OK;
}

esp_err_t tecla_ads1115_leer_millivolts(uint8_t channel, float *millivolts_out)
{
    if (millivolts_out == NULL) return ESP_ERR_INVALID_ARG;
    tecla_ads1115_sample_set_t sample_set = {0};
    const esp_err_t result = tecla_ads1115_leer_muestras(channel, 3U, &sample_set);
    if (result != ESP_OK) return result;
    *millivolts_out = sample_set.median_millivolts;
    return ESP_OK;
}
