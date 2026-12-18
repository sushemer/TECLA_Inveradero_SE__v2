/*
 * Prueba aislada: ADS1115 + hasta 4 sondas SEN0193, sin radio.
 * Imprime por canal A0-A3 los mV (mediana) y el % de humedad estimado.
 * La conversión a mV, la estimación y la validación del % son las mismas
 * del firmware del nodo (firmware/nodo/src/sensors).
 */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "driver/i2c.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"

#include "ads1115_conversion.h"
#include "sensor_validation.h"

static const char *TAG = "prueba_ads";

#define I2C_PUERTO I2C_NUM_0
#define I2C_HZ 100000U
#define I2C_TIMEOUT_MS 30U
#define REG_CONVERSION 0x00U
#define REG_CONFIG 0x01U
/* Igual que el nodo: inicio, PGA ±4.096 V, una conversión, 128 SPS, sin comparador. */
#define CFG_BASE (0x8000U | 0x0200U | 0x0100U | 0x0080U | 0x0003U)
#define MAX_MUESTRAS 16U

static const uint16_t s_seco_mv[4] = {
    CONFIG_PRUEBA_ADS_A0_SECO_MV, CONFIG_PRUEBA_ADS_A1_SECO_MV,
    CONFIG_PRUEBA_ADS_A2_SECO_MV, CONFIG_PRUEBA_ADS_A3_SECO_MV,
};
static const uint16_t s_mojado_mv[4] = {
    CONFIG_PRUEBA_ADS_A0_MOJADO_MV, CONFIG_PRUEBA_ADS_A1_MOJADO_MV,
    CONFIG_PRUEBA_ADS_A2_MOJADO_MV, CONFIG_PRUEBA_ADS_A3_MOJADO_MV,
};

static esp_err_t escribir_registro(uint8_t reg, uint16_t valor)
{
    const uint8_t bytes[] = {reg, (uint8_t)(valor >> 8), (uint8_t)valor};
    return i2c_master_write_to_device(I2C_PUERTO, CONFIG_PRUEBA_ADS_DIRECCION,
        bytes, sizeof(bytes), pdMS_TO_TICKS(I2C_TIMEOUT_MS));
}

static esp_err_t leer_registro(uint8_t reg, uint16_t *valor)
{
    uint8_t bytes[2] = {0};
    const esp_err_t err = i2c_master_write_read_device(I2C_PUERTO,
        CONFIG_PRUEBA_ADS_DIRECCION, &reg, 1, bytes, sizeof(bytes),
        pdMS_TO_TICKS(I2C_TIMEOUT_MS));
    if (err == ESP_OK) *valor = (uint16_t)(((uint16_t)bytes[0] << 8) | bytes[1]);
    return err;
}

static esp_err_t convertir(uint8_t canal, float *mv)
{
    const uint16_t mux = (uint16_t)(0x4000U + ((uint16_t)canal << 12));
    esp_err_t err = escribir_registro(REG_CONFIG, (uint16_t)(CFG_BASE | mux));
    if (err != ESP_OK) return err;
    bool lista = false;
    for (int i = 0; i < 6 && !lista; ++i) {
        uint16_t cfg = 0;
        err = leer_registro(REG_CONFIG, &cfg);
        if (err != ESP_OK) return err;
        lista = (cfg & 0x8000U) != 0U;
        if (!lista) vTaskDelay(pdMS_TO_TICKS(10));
    }
    if (!lista) return ESP_ERR_TIMEOUT;
    uint16_t crudo = 0;
    err = leer_registro(REG_CONVERSION, &crudo);
    if (err != ESP_OK) return err;
    return tecla_ads1115_raw_a_millivolts((int16_t)crudo, mv)
        ? ESP_OK : ESP_ERR_INVALID_RESPONSE;
}

static void ordenar(float *v, int n)
{
    for (int i = 1; i < n; ++i) {
        const float x = v[i];
        int j = i;
        while (j > 0 && v[j - 1] > x) { v[j] = v[j - 1]; --j; }
        v[j] = x;
    }
}

static void leer_canal(uint8_t canal)
{
    float muestras[MAX_MUESTRAS];
    const int n = CONFIG_PRUEBA_ADS_MUESTRAS;
    float descartada = 0.0f;
    /* La primera conversión tras cambiar de canal se descarta, como en el nodo. */
    esp_err_t err = convertir(canal, &descartada);
    for (int i = 0; err == ESP_OK && i < n; ++i) err = convertir(canal, &muestras[i]);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "A%u: el ADS dejó de responder (%s)", canal, esp_err_to_name(err));
        return;
    }
    ordenar(muestras, n);
    const float mediana = muestras[n / 2];
    const float rango = muestras[n - 1] - muestras[0];
    const uint16_t seco = s_seco_mv[canal];
    const uint16_t mojado = s_mojado_mv[canal];

    const char *estado;
    float pct = 0.0f;
    bool pct_valido = false;
    if (mediana <= CONFIG_PRUEBA_ADS_SENAL_BAJA_MV) {
        estado = "SIN SONDA (señal baja: desconectada o solo pull-down)";
    } else if (mediana < CONFIG_PRUEBA_ADS_SENAL_ANALOGICA_MIN_MV) {
        estado = "AMBIGUO (ni sonda ni entrada vacía clara)";
    } else if (seco == 0U || mojado == 0U || seco <= mojado) {
        estado = "SIN CALIBRAR (ajuste seco/mojado en menuconfig)";
    } else if (mediana > (float)seco + CONFIG_PRUEBA_ADS_SECO_MARGEN_MV) {
        estado = "FUERA DE RANGO: más seco que la calibración (¿sonda al aire o entrada flotante?)";
    } else if (mediana < (float)mojado) {
        estado = "FUERA DE RANGO: más mojado que la calibración";
    } else {
        pct_valido = tecla_sen0193_porcentaje_validado(mediana, seco, mojado,
            CONFIG_PRUEBA_ADS_SECO_MARGEN_MV, true, true, &pct);
        estado = pct_valido ? "VÁLIDA" : "NO VÁLIDA";
    }
    if (pct_valido) {
        ESP_LOGI(TAG, "A%u: %7.1f mV (min %.1f, max %.1f, rango %.1f) | humedad %5.1f %% | %s | seco %u / mojado %u",
            canal, mediana, muestras[0], muestras[n - 1], rango, pct, estado, seco, mojado);
    } else {
        ESP_LOGW(TAG, "A%u: %7.1f mV (min %.1f, max %.1f, rango %.1f) | humedad  --   | %s | seco %u / mojado %u",
            canal, mediana, muestras[0], muestras[n - 1], rango, estado, seco, mojado);
    }
}

void app_main(void)
{
    const i2c_config_t cfg = {
        .mode = I2C_MODE_MASTER,
        .sda_io_num = CONFIG_PRUEBA_ADS_SDA_GPIO,
        .scl_io_num = CONFIG_PRUEBA_ADS_SCL_GPIO,
        .sda_pullup_en = GPIO_PULLUP_ENABLE,
        .scl_pullup_en = GPIO_PULLUP_ENABLE,
        .master.clk_speed = I2C_HZ,
    };
    ESP_ERROR_CHECK(i2c_param_config(I2C_PUERTO, &cfg));
    ESP_ERROR_CHECK(i2c_driver_install(I2C_PUERTO, I2C_MODE_MASTER, 0, 0, 0));
    ESP_LOGI(TAG, "ADS1115 en 0x%02X, SDA GPIO%d, SCL GPIO%d; %d muestras por canal; lectura cada %d s",
        CONFIG_PRUEBA_ADS_DIRECCION, CONFIG_PRUEBA_ADS_SDA_GPIO,
        CONFIG_PRUEBA_ADS_SCL_GPIO, CONFIG_PRUEBA_ADS_MUESTRAS,
        CONFIG_PRUEBA_ADS_INTERVALO_S);

    for (uint32_t ronda = 1;; ++ronda) {
        uint16_t cfg_actual = 0;
        const esp_err_t err = leer_registro(REG_CONFIG, &cfg_actual);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "Ronda %lu: el ADS1115 NO RESPONDE en 0x%02X (%s). Revise 3V3, GND, SDA→GPIO%d, SCL→GPIO%d y ADDR→GND. No es un problema de sonda.",
                (unsigned long)ronda, CONFIG_PRUEBA_ADS_DIRECCION, esp_err_to_name(err),
                CONFIG_PRUEBA_ADS_SDA_GPIO, CONFIG_PRUEBA_ADS_SCL_GPIO);
        } else {
            ESP_LOGI(TAG, "---- Ronda %lu ----", (unsigned long)ronda);
            for (uint8_t canal = 0; canal < 4; ++canal) leer_canal(canal);
        }
        vTaskDelay(pdMS_TO_TICKS((uint32_t)CONFIG_PRUEBA_ADS_INTERVALO_S * 1000U));
    }
}
