/*
 * Prueba aislada: ADS1115 + hasta 4 sondas SEN0193, sin radio.
 * Imprime por canal A0-A3 los mV (mediana) y el % de humedad estimado.
 * La conversión a mV, la estimación y la validación del % son las mismas
 * del firmware del nodo (firmware/nodo/src/sensors).
 */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "driver/gpio.h"
#include "driver/i2c.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"

#include "ads1115_conversion.h"
#include "sensor_validation.h"
#include "sen0193_pulldown.h"

static const char *TAG = "prueba_ads";

#define I2C_PUERTO I2C_NUM_0
#define I2C_HZ 100000U
#define I2C_TIMEOUT_MS 30U
#define REG_CONVERSION 0x00U
#define REG_CONFIG 0x01U
/* Igual que el nodo: inicio, PGA ±4.096 V, una conversión, 128 SPS, sin comparador. */
#define CFG_BASE (0x8000U | 0x0200U | 0x0100U | 0x0080U | 0x0003U)
#define MAX_MUESTRAS 16U

/* Dirección en uso: la configurada o la que conteste en 0x48-0x4B. */
static uint8_t s_dir = CONFIG_PRUEBA_ADS_DIRECCION;

static const tecla_sen0193_pulldown_t s_modelo = {
    .pulldown_ohms = CONFIG_PRUEBA_ADS_PULLDOWN_OHMS,
    .rs_base_ohms = CONFIG_PRUEBA_ADS_RS_BASE_OHMS,
    .rs_slope_milliohm_per_mv = CONFIG_PRUEBA_ADS_RS_SLOPE_MILLIOHM_PER_MV,
};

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
    return i2c_master_write_to_device(I2C_PUERTO, s_dir,
        bytes, sizeof(bytes), pdMS_TO_TICKS(I2C_TIMEOUT_MS));
}

static esp_err_t leer_registro(uint8_t reg, uint16_t *valor)
{
    uint8_t bytes[2] = {0};
    const esp_err_t err = i2c_master_write_read_device(I2C_PUERTO,
        s_dir, &reg, 1, bytes, sizeof(bytes),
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

    /* Voc: lo que mediría la sonda sin el pull-down. El % y su validez se
     * calculan sobre la Voc; la detección de "sin sonda" usa los mV medidos. */
    float voc = -1.0f;
    const bool voc_valida = tecla_sen0193_voc_desde_medido(&s_modelo, mediana, &voc);
    float seco_ef = (float)seco, mojado_ef = (float)mojado;
    (void)tecla_sen0193_medido_desde_voc(&s_modelo, (float)seco, &seco_ef);
    (void)tecla_sen0193_medido_desde_voc(&s_modelo, (float)mojado, &mojado_ef);

    const char *estado;
    float pct = 0.0f;
    bool pct_valido = false;
    if (mediana <= CONFIG_PRUEBA_ADS_SENAL_BAJA_MV) {
        estado = "SIN SONDA (señal baja: desconectada o solo pull-down)";
    } else if (mediana < CONFIG_PRUEBA_ADS_SENAL_ANALOGICA_MIN_MV) {
        estado = "AMBIGUO (ni sonda ni entrada vacía clara)";
    } else if (seco == 0U || mojado == 0U || seco <= mojado) {
        estado = "SIN CALIBRAR (ajuste seco/mojado en menuconfig)";
    } else if (mediana < mojado_ef - 200.0f) {
        estado = "SIN SONDA o entrada flotante (sin pull-down)";
    } else if (!voc_valida) {
        estado = "NO VÁLIDA: el modelo del pull-down no da una Voc (revise R, a y b)";
    } else if (voc > (float)seco + CONFIG_PRUEBA_ADS_SECO_MARGEN_MV) {
        estado = "FUERA DE RANGO: más seco que la calibración (¿sonda al aire o entrada flotante?)";
    } else if (voc < (float)mojado) {
        estado = "FUERA DE RANGO: más mojado que la calibración";
    } else {
        pct_valido = tecla_sen0193_porcentaje_validado(voc, seco, mojado,
            CONFIG_PRUEBA_ADS_SECO_MARGEN_MV, true, true, &pct);
        estado = pct_valido ? "VÁLIDA" : "NO VÁLIDA";
    }
    if (pct_valido) {
        ESP_LOGI(TAG, "A%u: medido %7.1f mV (min %.1f, max %.1f, rango %.1f) | Voc %7.1f mV | humedad %5.1f %% | %s | calib. sin R %u/%u, con R=%lu Ω %.0f/%.0f mV",
            canal, mediana, muestras[0], muestras[n - 1], rango, voc, pct, estado,
            seco, mojado, (unsigned long)s_modelo.pulldown_ohms, seco_ef, mojado_ef);
    } else {
        ESP_LOGW(TAG, "A%u: medido %7.1f mV (min %.1f, max %.1f, rango %.1f) | Voc %7.1f mV | humedad  --   | %s | calib. sin R %u/%u, con R=%lu Ω %.0f/%.0f mV",
            canal, mediana, muestras[0], muestras[n - 1], rango, voc, estado,
            seco, mojado, (unsigned long)s_modelo.pulldown_ohms, seco_ef, mojado_ef);
    }
}

static bool contesta(uint8_t dir)
{
    i2c_cmd_handle_t cmd = i2c_cmd_link_create();
    i2c_master_start(cmd);
    i2c_master_write_byte(cmd, (uint8_t)(dir << 1) | I2C_MASTER_WRITE, true);
    i2c_master_stop(cmd);
    const esp_err_t err = i2c_master_cmd_begin(I2C_PUERTO, cmd, pdMS_TO_TICKS(I2C_TIMEOUT_MS));
    i2c_cmd_link_delete(cmd);
    return err == ESP_OK;
}

/* Antes de instalar el I2C: con pull-up, una línea sana en reposo lee ALTO. */
static void revisar_lineas(void)
{
    const int pines[2] = {CONFIG_PRUEBA_ADS_SDA_GPIO, CONFIG_PRUEBA_ADS_SCL_GPIO};
    const char *nombres[2] = {"SDA", "SCL"};
    for (int i = 0; i < 2; ++i) {
        gpio_reset_pin((gpio_num_t)pines[i]);
        gpio_set_direction((gpio_num_t)pines[i], GPIO_MODE_INPUT);
        gpio_set_pull_mode((gpio_num_t)pines[i], GPIO_PULLUP_ONLY);
    }
    vTaskDelay(pdMS_TO_TICKS(5));
    for (int i = 0; i < 2; ++i) {
        const int nivel = gpio_get_level((gpio_num_t)pines[i]);
        if (nivel) {
            ESP_LOGI(TAG, "%s (GPIO%d) en reposo: ALTO (correcto)", nombres[i], pines[i]);
        } else {
            ESP_LOGE(TAG, "%s (GPIO%d) en reposo: BAJO. La línea está en corto a GND, trabada por el ADS o el módulo sin alimentación. Revise cableado y 3V3.",
                nombres[i], pines[i]);
        }
    }
}

static void escanear_bus(void)
{
    int encontrados = 0;
    char lista[200] = "";
    size_t usado = 0;
    for (uint8_t dir = 0x03; dir <= 0x77; ++dir) {
        if (!contesta(dir)) continue;
        ++encontrados;
        if (usado < sizeof(lista) - 6)
            usado += (size_t)snprintf(lista + usado, sizeof(lista) - usado, " 0x%02X", dir);
    }
    if (encontrados)
        ESP_LOGI(TAG, "Escaneo I2C: %d dispositivo(s) responden:%s", encontrados, lista);
    else
        ESP_LOGE(TAG, "Escaneo I2C: NINGÚN dispositivo responde (0x03-0x77). Revise 3V3, GND, SDA y SCL.");
}

static void elegir_direccion(void)
{
    if (contesta(s_dir)) {
        ESP_LOGI(TAG, "ADS1115 responde en 0x%02X", s_dir);
        return;
    }
    for (uint8_t dir = 0x48; dir <= 0x4B; ++dir) {
        if (dir != s_dir && contesta(dir)) {
            ESP_LOGW(TAG, "No responde en 0x%02X pero sí en 0x%02X; se usará 0x%02X (revise el pin ADDR: GND=0x48, VDD=0x49, SDA=0x4A, SCL=0x4B)",
                s_dir, dir, dir);
            s_dir = dir;
            return;
        }
    }
    ESP_LOGE(TAG, "Ninguna dirección del ADS1115 (0x48-0x4B) responde");
}

void app_main(void)
{
    revisar_lineas();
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
    escanear_bus();
    elegir_direccion();
    ESP_LOGI(TAG, "ADS1115 en 0x%02X, SDA GPIO%d, SCL GPIO%d; %d muestras por canal; lectura cada %d s",
        s_dir, CONFIG_PRUEBA_ADS_SDA_GPIO,
        CONFIG_PRUEBA_ADS_SCL_GPIO, CONFIG_PRUEBA_ADS_MUESTRAS,
        CONFIG_PRUEBA_ADS_INTERVALO_S);

    for (uint32_t ronda = 1;; ++ronda) {
        uint16_t cfg_actual = 0;
        const esp_err_t err = leer_registro(REG_CONFIG, &cfg_actual);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "Ronda %lu: el ADS1115 NO RESPONDE en 0x%02X (%s). Revise 3V3, GND, SDA→GPIO%d, SCL→GPIO%d y ADDR→GND. No es un problema de sonda.",
                (unsigned long)ronda, s_dir, esp_err_to_name(err),
                CONFIG_PRUEBA_ADS_SDA_GPIO, CONFIG_PRUEBA_ADS_SCL_GPIO);
        } else {
            ESP_LOGI(TAG, "---- Ronda %lu ----", (unsigned long)ronda);
            for (uint8_t canal = 0; canal < 4; ++canal) leer_canal(canal);
        }
        vTaskDelay(pdMS_TO_TICKS((uint32_t)CONFIG_PRUEBA_ADS_INTERVALO_S * 1000U));
    }
}
