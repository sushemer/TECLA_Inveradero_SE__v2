#include "configuracion_prueba.h"

#include <inttypes.h>
#include <stddef.h>

#include "esp_log.h"

static const char *TAG = "config_prueba";

#if CONFIG_PRUEBA_PERFIL_C3_NODO_1_3
#if defined(CONFIG_PRUEBA_ID_NODO_C3) && CONFIG_PRUEBA_ID_NODO_C3
#define ID_NODO_PRUEBA 3U
#define PERFIL_NODO_PRUEBA PRUEBA_PERFIL_NODO_3
#else
#define ID_NODO_PRUEBA 1U
#define PERFIL_NODO_PRUEBA PRUEBA_PERFIL_NODO_1
#endif
#elif CONFIG_PRUEBA_PERFIL_C3_NODO_2
#define ID_NODO_PRUEBA 2U
#define PERFIL_NODO_PRUEBA PRUEBA_PERFIL_NODO_2
#elif CONFIG_PRUEBA_PERFIL_DEVKIT_NODO_4
#define ID_NODO_PRUEBA 4U
#define PERFIL_NODO_PRUEBA PRUEBA_PERFIL_NODO_4
#else
#error "Selecciona un perfil de nodo compatible con el target ESP-IDF"
#endif

#if defined(CONFIG_PRUEBA_LEER_DHT22) && CONFIG_PRUEBA_LEER_DHT22
#define CARGA_DHT22 true
#else
#define CARGA_DHT22 false
#endif
#if defined(CONFIG_PRUEBA_LEER_VEML7700) && CONFIG_PRUEBA_LEER_VEML7700
#define CARGA_VEML7700 true
#else
#define CARGA_VEML7700 false
#endif
#if defined(CONFIG_PRUEBA_LEER_ADS1115) && CONFIG_PRUEBA_LEER_ADS1115
#define CARGA_ADS1115 true
#else
#define CARGA_ADS1115 false
#endif
#if defined(CONFIG_PRUEBA_LEER_SEN0193_1) && CONFIG_PRUEBA_LEER_SEN0193_1
#define CARGA_SEN0193_1 true
#else
#define CARGA_SEN0193_1 false
#endif
#if defined(CONFIG_PRUEBA_LEER_SEN0193_2) && CONFIG_PRUEBA_LEER_SEN0193_2
#define CARGA_SEN0193_2 true
#else
#define CARGA_SEN0193_2 false
#endif
#if defined(CONFIG_PRUEBA_LEER_SEN0193_3) && CONFIG_PRUEBA_LEER_SEN0193_3
#define CARGA_SEN0193_3 true
#else
#define CARGA_SEN0193_3 false
#endif
#if defined(CONFIG_PRUEBA_LEER_SEN0193_4) && CONFIG_PRUEBA_LEER_SEN0193_4
#define CARGA_SEN0193_4 true
#else
#define CARGA_SEN0193_4 false
#endif

#if CONFIG_PRUEBA_MODO_CPU_ACTIVO
#define MODO_PRUEBA PRUEBA_MODO_CPU
#elif CONFIG_PRUEBA_MODO_ESPNOW_TX
#define MODO_PRUEBA PRUEBA_MODO_TX
#elif CONFIG_PRUEBA_MODO_ESPNOW_RX
#define MODO_PRUEBA PRUEBA_MODO_RX
#elif CONFIG_PRUEBA_MODO_DEEP_SLEEP
#define MODO_PRUEBA PRUEBA_MODO_DEEP_SLEEP
#else
#define MODO_PRUEBA PRUEBA_MODO_CICLO_NORMAL
#endif

#if defined(CONFIG_PRUEBA_TIEMPO_VENTANA_ACTIVA_S)
#define VENTANA_ESTADO_S CONFIG_PRUEBA_TIEMPO_VENTANA_ACTIVA_S
#else
#define VENTANA_ESTADO_S 0U
#endif

#if defined(CONFIG_PRUEBA_INTERVALO_LECTURAS_S)
#define INTERVALO_LECTURAS_S CONFIG_PRUEBA_INTERVALO_LECTURAS_S
#else
#define INTERVALO_LECTURAS_S 600U
#endif

#if defined(CONFIG_PRUEBA_CICLO_USAR_DEEP_SLEEP) && CONFIG_PRUEBA_CICLO_USAR_DEEP_SLEEP
#define CICLO_USAR_SUENO true
#define DURACION_SUENO_CICLO_S CONFIG_PRUEBA_DURACION_DEEP_SLEEP_CICLO_S
#else
#define CICLO_USAR_SUENO false
#define DURACION_SUENO_CICLO_S 0U
#endif

#if defined(CONFIG_PRUEBA_DEEP_SLEEP_DESPERTAR_TIMER) && CONFIG_PRUEBA_DEEP_SLEEP_DESPERTAR_TIMER
#define PRUEBA_SUENO_CON_TIMER true
#define DURACION_SUENO_TEST_S CONFIG_PRUEBA_DURACION_DEEP_SLEEP_TEST_S
#else
#define PRUEBA_SUENO_CON_TIMER false
#define DURACION_SUENO_TEST_S 0U
#endif

#if defined(CONFIG_PRUEBA_LOG_LECTURAS) && CONFIG_PRUEBA_LOG_LECTURAS
#define IMPRIMIR_LECTURAS true
#else
#define IMPRIMIR_LECTURAS false
#endif

#if defined(CONFIG_PRUEBA_CICLO_TX) && CONFIG_PRUEBA_CICLO_TX
#define CICLO_TX true
#else
#define CICLO_TX false
#endif

#if defined(CONFIG_PRUEBA_CICLO_RX) && CONFIG_PRUEBA_CICLO_RX
#define CICLO_RX true
#else
#define CICLO_RX false
#endif

#if defined(CONFIG_PRUEBA_CICLO_RX_ANTES_TX) && CONFIG_PRUEBA_CICLO_RX_ANTES_TX
#define CICLO_RX_PRIMERO true
#else
#define CICLO_RX_PRIMERO false
#endif

#if defined(CONFIG_PRUEBA_CICLO_ESPERA_TX_MS)
#define CICLO_ESPERA_TX_MS CONFIG_PRUEBA_CICLO_ESPERA_TX_MS
#else
#define CICLO_ESPERA_TX_MS 100U
#endif

#if defined(CONFIG_PRUEBA_VENTANA_RX_CICLO_S)
#define VENTANA_RX_CICLO_S CONFIG_PRUEBA_VENTANA_RX_CICLO_S
#else
#define VENTANA_RX_CICLO_S 0U
#endif

static const configuracion_prueba_t s_config = {
    .nodo = {
        .id_nodo = ID_NODO_PRUEBA,
        .perfil_nodo = PERFIL_NODO_PRUEBA,
        .modo = MODO_PRUEBA,
        .ventana_estado_s = VENTANA_ESTADO_S,
        .espera_inicial_s = CONFIG_PRUEBA_ESPERA_INICIAL_S,
        .intervalo_lecturas_s = INTERVALO_LECTURAS_S,
        .ventana_rx_ciclo_s = VENTANA_RX_CICLO_S,
        .ciclo_usar_deep_sleep = CICLO_USAR_SUENO,
        .duracion_deep_sleep_ciclo_s = DURACION_SUENO_CICLO_S,
        .deep_sleep_despertar_timer = PRUEBA_SUENO_CON_TIMER,
        .duracion_deep_sleep_test_s = DURACION_SUENO_TEST_S,
        .log_lecturas = IMPRIMIR_LECTURAS,
    },
    .comunicacion = {
        .canal = CONFIG_PRUEBA_ESPNOW_CANAL,
#if defined(CONFIG_PRUEBA_ESPNOW_INTERVALO_TRANSMISION_MS)
        .intervalo_transmision_ms = CONFIG_PRUEBA_ESPNOW_INTERVALO_TRANSMISION_MS,
#else
        .intervalo_transmision_ms = 1000U,
#endif
        .ciclo_tx = CICLO_TX,
        .ciclo_espera_tx_ms = CICLO_ESPERA_TX_MS,
        .ciclo_rx = CICLO_RX,
        .ciclo_rx_antes_tx = CICLO_RX_PRIMERO,
    },
    .cargas = {
        .dht22 = CARGA_DHT22,
        .veml7700 = CARGA_VEML7700,
        .ads1115 = CARGA_ADS1115,
        .sen0193 = {
            CARGA_SEN0193_1, CARGA_SEN0193_2,
            CARGA_SEN0193_3, CARGA_SEN0193_4,
        },
    },
};

const configuracion_prueba_t *configuracion_prueba_obtener(void)
{
    return &s_config;
}

const char *configuracion_prueba_nombre_modo(prueba_modo_operacion_t modo)
{
    switch (modo) {
    case PRUEBA_MODO_CPU: return "CPU_ACTIVO";
    case PRUEBA_MODO_TX: return "ESPNOW_TX";
    case PRUEBA_MODO_RX: return "ESPNOW_RX";
    case PRUEBA_MODO_DEEP_SLEEP: return "DEEP_SLEEP";
    case PRUEBA_MODO_CICLO_NORMAL: return "CICLO_NORMAL";
    default: return "MODO_INVALIDO";
    }
}

bool configuracion_prueba_validar(const configuracion_prueba_t *config)
{
    if (config == NULL) return false;

    if ((config->nodo.perfil_nodo == PRUEBA_PERFIL_NODO_1 ||
         config->nodo.perfil_nodo == PRUEBA_PERFIL_NODO_3) &&
        (config->nodo.id_nodo != 1U && config->nodo.id_nodo != 3U)) {
        ESP_LOGE(TAG, "Perfil C3 sin VEML7700 requiere ID de nodo 1 o 3");
        return false;
    }
    if (config->nodo.perfil_nodo == PRUEBA_PERFIL_NODO_2 &&
        config->nodo.id_nodo != 2U) {
        ESP_LOGE(TAG, "Perfil C3 con VEML7700 requiere ID de nodo 2");
        return false;
    }
    if (config->nodo.perfil_nodo == PRUEBA_PERFIL_NODO_4 &&
        config->nodo.id_nodo != 4U) {
        ESP_LOGE(TAG, "Perfil DevKit/WROOM requiere ID de nodo 4");
        return false;
    }
    if (config->nodo.modo == PRUEBA_MODO_CICLO_NORMAL &&
        config->nodo.intervalo_lecturas_s == 0U) {
        ESP_LOGE(TAG, "El ciclo normal requiere intervalo de lectura mayor a cero");
        return false;
    }
    if (config->comunicacion.ciclo_rx && config->nodo.ventana_rx_ciclo_s == 0U) {
        ESP_LOGE(TAG, "La ventana RX del ciclo debe ser mayor a cero");
        return false;
    }
    return true;
}

void configuracion_prueba_mostrar(const configuracion_prueba_t *config)
{
    if (config == NULL) return;

#if CONFIG_IDF_TARGET_ESP32C3
    ESP_LOGI(TAG, "Target=ESP32-C3 SuperMini; perfil=%u", (unsigned)config->nodo.perfil_nodo);
#elif CONFIG_IDF_TARGET_ESP32
    ESP_LOGI(TAG, "Target=ESP32 DevKit/WROOM-32; perfil=%u", (unsigned)config->nodo.perfil_nodo);
#endif
    ESP_LOGI(TAG, "Nodo=%u, modo=%s, ventana=%" PRIu32 " s",
             (unsigned)config->nodo.id_nodo,
             configuracion_prueba_nombre_modo(config->nodo.modo),
             config->nodo.ventana_estado_s);
    ESP_LOGI(TAG, "GPIO: DHT22=%d, I2C SDA=%d, SCL=%d",
             CONFIG_PRUEBA_GPIO_DHT22, CONFIG_PRUEBA_GPIO_I2C_SDA,
             CONFIG_PRUEBA_GPIO_I2C_SCL);
    ESP_LOGI(TAG, "Lecturas habilitadas (no conmutan VCC): DHT22=%u VEML7700=%u ADS1115=%u SEN0193=%u%u%u%u",
             (unsigned)config->cargas.dht22, (unsigned)config->cargas.veml7700,
             (unsigned)config->cargas.ads1115,
             (unsigned)config->cargas.sen0193[0], (unsigned)config->cargas.sen0193[1],
             (unsigned)config->cargas.sen0193[2], (unsigned)config->cargas.sen0193[3]);
    ESP_LOGI(TAG, "ESP-NOW canal=%u; ciclo TX=%u espera_TX=%" PRIu32 " ms RX=%u orden_RX_antes_TX=%u",
             (unsigned)config->comunicacion.canal,
             (unsigned)config->comunicacion.ciclo_tx,
             config->comunicacion.ciclo_espera_tx_ms,
             (unsigned)config->comunicacion.ciclo_rx,
             (unsigned)config->comunicacion.ciclo_rx_antes_tx);
}
