#include <inttypes.h>
#include <stddef.h>
#include <stdint.h>

#include "comunicacion/prueba_espnow.h"
#include "configuracion/configuracion_prueba.h"
#include "energia/sueno_profundo.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_sleep.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sensores/lectura_dispositivos.h"

static const char *TAG = "banco_consumo";

static bool ventana_terminada(TickType_t inicio, uint32_t duracion_s)
{
    if (duracion_s == 0U) return false;
    const TickType_t limite = pdMS_TO_TICKS(duracion_s * 1000U);
    return (TickType_t)(xTaskGetTickCount() - inicio) >= limite;
}

static void esperar_si_arranque_frio(const prueba_nodo_config_t *nodo)
{
    if (esp_sleep_get_wakeup_cause() != ESP_SLEEP_WAKEUP_UNDEFINED) {
        ESP_LOGI(TAG, "Despertar de deep sleep: omito la espera de conexión del instrumento");
        return;
    }
    if (nodo->espera_inicial_s > 0U) {
        ESP_LOGI(TAG, "Conecta el instrumento; inicio en %u s",
                 (unsigned)nodo->espera_inicial_s);
        vTaskDelay(pdMS_TO_TICKS(nodo->espera_inicial_s * 1000U));
    }
}

static bool iniciar_sensores(const configuracion_prueba_t *config)
{
    const esp_err_t err = lectura_dispositivos_iniciar(&config->cargas);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "No se pudieron iniciar los sensores: %s", esp_err_to_name(err));
        return false;
    }
    return true;
}

static void ejecutar_cpu_activa(const configuracion_prueba_t *config)
{
    esperar_si_arranque_frio(&config->nodo);
    ESP_LOGI(TAG, "CPU activa; sin TX/RX ni lecturas de sensores por software. Las ramas físicas pueden seguir alimentadas");

    const TickType_t inicio = xTaskGetTickCount();
    TickType_t siguiente_cesion = inicio + pdMS_TO_TICKS(1000U);
    volatile uint32_t trabajo_cpu = 1U;
    while (!ventana_terminada(inicio, config->nodo.ventana_estado_s)) {
        trabajo_cpu = trabajo_cpu * 1664525U + 1013904223U;
        if (xTaskGetTickCount() >= siguiente_cesion) {
            /* Deja ejecutar IDLE para alimentar el watchdog sin apagar la carga de CPU. */
            vTaskDelay(1);
            siguiente_cesion = xTaskGetTickCount() + pdMS_TO_TICKS(1000U);
        }
    }
    (void)trabajo_cpu;
}

static void ejecutar_transmision_periodica(const configuracion_prueba_t *config)
{
    esperar_si_arranque_frio(&config->nodo);
    esp_err_t err = prueba_espnow_iniciar(config->comunicacion.canal, true);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "No se pudo iniciar ESP-NOW TX: %s", esp_err_to_name(err));
        return;
    }

    ESP_LOGI(TAG, "TX broadcast cada %" PRIu32 " ms; aceptación local no confirma recepción",
             config->comunicacion.intervalo_transmision_ms);
    const TickType_t inicio = xTaskGetTickCount();
    do {
        err = prueba_espnow_transmitir();
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "esp_now_send no aceptó la trama: %s", esp_err_to_name(err));
        }
        vTaskDelay(pdMS_TO_TICKS(config->comunicacion.intervalo_transmision_ms));
    } while (!ventana_terminada(inicio, config->nodo.ventana_estado_s));

    prueba_espnow_detener();
}

static void ejecutar_recepcion_continua(const configuracion_prueba_t *config)
{
    esperar_si_arranque_frio(&config->nodo);
    const esp_err_t err = prueba_espnow_iniciar(config->comunicacion.canal, false);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "No se pudo iniciar ESP-NOW RX: %s", esp_err_to_name(err));
        return;
    }

    ESP_LOGI(TAG, "RX continuo en canal %u; ventana=%" PRIu32 " s (0=indefinida)",
             (unsigned)config->comunicacion.canal, config->nodo.ventana_estado_s);
    if (config->nodo.ventana_estado_s == 0U) {
        for (;;) vTaskDelay(pdMS_TO_TICKS(1000));
    }
    vTaskDelay(pdMS_TO_TICKS(config->nodo.ventana_estado_s * 1000U));
    ESP_LOGI(TAG, "Tramas recibidas en la ventana: %" PRIu32,
             prueba_espnow_paquetes_recibidos());
    prueba_espnow_detener();
}

static void ejecutar_prueba_deep_sleep(const configuracion_prueba_t *config)
{
    esperar_si_arranque_frio(&config->nodo);
    (void)energia_entrar_sueno_profundo(config->nodo.deep_sleep_despertar_timer,
                                        config->nodo.duracion_deep_sleep_test_s);
}

static void esperar_ventana_rx(const prueba_nodo_config_t *nodo)
{
    if (nodo->ventana_rx_ciclo_s > 0U) {
        vTaskDelay(pdMS_TO_TICKS(nodo->ventana_rx_ciclo_s * 1000U));
    }
}

static void ejecutar_comunicacion_de_ciclo(const configuracion_prueba_t *config)
{
    const bool transmitir = config->comunicacion.ciclo_tx;
    const bool recibir = config->comunicacion.ciclo_rx;
    if (!transmitir && !recibir) return;

    esp_err_t err = prueba_espnow_iniciar(config->comunicacion.canal, transmitir);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "No se pudo iniciar ESP-NOW del ciclo: %s", esp_err_to_name(err));
        return;
    }

    if (recibir && config->comunicacion.ciclo_rx_antes_tx) {
        esperar_ventana_rx(&config->nodo);
    }
    if (transmitir) {
        err = prueba_espnow_transmitir();
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "La trama de ciclo no fue aceptada localmente: %s", esp_err_to_name(err));
        }
        /* esp_now_send es asíncrono; conserva la radio activa para completar el envío. */
        if (!recibir || config->comunicacion.ciclo_rx_antes_tx) {
            vTaskDelay(pdMS_TO_TICKS(config->comunicacion.ciclo_espera_tx_ms));
        }
    }
    if (recibir && !config->comunicacion.ciclo_rx_antes_tx) {
        esperar_ventana_rx(&config->nodo);
    }

    ESP_LOGI(TAG, "Fin de comunicación; tramas RX observadas=%" PRIu32,
             prueba_espnow_paquetes_recibidos());
    prueba_espnow_detener();
}

static void ejecutar_ciclo_normal(const configuracion_prueba_t *config)
{
    esperar_si_arranque_frio(&config->nodo);
    (void)iniciar_sensores(config);

    for (;;) {
        ESP_LOGI(TAG, "Inicio de ciclo nodo %u", (unsigned)config->nodo.id_nodo);
        lectura_dispositivos_leer(&config->cargas, config->nodo.log_lecturas);
        ejecutar_comunicacion_de_ciclo(config);

        if (config->nodo.ciclo_usar_deep_sleep) {
            const bool sleep_started = energia_entrar_sueno_profundo(
                true, config->nodo.duracion_deep_sleep_ciclo_s);
            if (!sleep_started) {
                ESP_LOGE(TAG, "Sleep falló; espero el intervalo antes de volver a intentar");
                vTaskDelay(pdMS_TO_TICKS(config->nodo.intervalo_lecturas_s * 1000U));
                continue;
            }
        }

        /* Cero elimina la pausa intencional para pruebas rápidas de sensores. */
        if (config->nodo.intervalo_lecturas_s > 0U) {
            vTaskDelay(pdMS_TO_TICKS(config->nodo.intervalo_lecturas_s * 1000U));
        }
    }
}

void app_main(void)
{
    const configuracion_prueba_t *config = configuracion_prueba_obtener();
    configuracion_prueba_mostrar(config);
    if (!configuracion_prueba_validar(config)) {
        ESP_LOGE(TAG, "Configuración incompatible; prueba detenida");
        return;
    }

    switch (config->nodo.modo) {
    case PRUEBA_MODO_CPU:
        ejecutar_cpu_activa(config);
        break;
    case PRUEBA_MODO_TX:
        ejecutar_transmision_periodica(config);
        break;
    case PRUEBA_MODO_RX:
        ejecutar_recepcion_continua(config);
        break;
    case PRUEBA_MODO_DEEP_SLEEP:
        ejecutar_prueba_deep_sleep(config);
        return;
    case PRUEBA_MODO_CICLO_NORMAL:
        ejecutar_ciclo_normal(config);
        return;
    default:
        ESP_LOGE(TAG, "Modo desconocido");
        return;
    }

    ESP_LOGI(TAG, "Ventana de prueba terminada; tarea suspendida");
    vTaskSuspend(NULL);
}
