#include "esp_log.h"
#include "../actuators/led_actuator.h"
#if defined(CONFIG_TECLA_NODE_LED_ACTUATOR) && CONFIG_TECLA_NODE_LED_ACTUATOR
#include "esp_timer.h"
static int64_t s_led_cycle_started_us;
#endif
#if defined(CONFIG_TECLA_NODE_KEEP_AWAKE_FOR_TESTS) && CONFIG_TECLA_NODE_KEEP_AWAKE_FOR_TESTS
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#endif
#include "../power/retry_policy.h"
#include "../power/battery_adc_espidf.h"

#include "modo_operacion.h"
#include "../sensors/lectura_sensores.h"
#include "../configuracion/configuracion_sensores.h"
#include "../configuracion/configuracion_remota.h"
#include "../storage/configuracion_nvs.h"
#include "../storage/node_identity_nvs.h"
#include "../storage/node_identity.h"
#include "esp_mac.h"
#include "../storage/cadencia_gateway_nvs.h"
#if defined(CONFIG_TECLA_NODE_TIMER_DEEP_SLEEP) && CONFIG_TECLA_NODE_TIMER_DEEP_SLEEP
#include "esp_attr.h"
#include "esp_random.h"
#include "esp_sleep.h"
#include "esp_system.h"
#endif
#if defined(CONFIG_TECLA_NODE_IDENTITY_CONSOLE) && CONFIG_TECLA_NODE_IDENTITY_CONSOLE
#include "../storage/node_identity_console.h"
#endif
#if defined(CONFIG_TECLA_NODE_ESPNOW_ENABLE) && CONFIG_TECLA_NODE_ESPNOW_ENABLE
#include "../radio/node_wire_v3_espnow.h"
#include "esp_wifi.h"
#endif

static const char *TAG = "nodo";
static tecla_battery_reading_t s_battery_reading = {
    .battery_millivolts = UINT16_MAX,
    .percent_estimate = UINT8_MAX,
    .valid_adc_samples = 0U,
};
#ifndef CONFIG_TECLA_NODE_RETRY_JITTER_MAX_SECONDS
#define CONFIG_TECLA_NODE_RETRY_JITTER_MAX_SECONDS 0
#endif
static uint32_t s_gateway_directed_wake_seconds =
    TECLA_NODE_GATEWAY_WAKE_INITIAL_SECONDS;

static const char *nombre_tipo_lectura(uint8_t tipo)
{
    switch (tipo) {
    case TECLA_TIPO_VALOR_TEMPERATURA: return "temperatura_C";
    case TECLA_TIPO_VALOR_HUMEDAD: return "humedad_pct";
    case TECLA_TIPO_VALOR_HUMEDAD_SUELO: return "humedad_suelo_pct";
    case TECLA_TIPO_VALOR_LUZ: return "iluminancia_lux";
    case TECLA_TIPO_VALOR_DIAGNOSTICO_MILLIVOLTS: return "diagnostico_mV";
    default: return "tipo_desconocido";
    }
}

static const char *nombre_estado_lectura(uint8_t estado)
{
    switch (estado) {
    case TECLA_ESTADO_SENSOR_FUNCIONANDO: return "OK";
    case TECLA_ESTADO_SENSOR_SIN_LECTURA: return "SIN_LECTURA";
    case TECLA_ESTADO_SENSOR_LECTURA_INVALIDA: return "INVALIDA";
    case TECLA_ESTADO_SENSOR_DESCONECTADO: return "DESCONECTADO";
    case TECLA_ESTADO_SENSOR_ERROR: return "ERROR";
    default: return "ESTADO_DESCONOCIDO";
    }
}

static void terminar_ciclo_nodo(const tecla_configuracion_nodo_t *configuration,
                                bool communication_failed,
                                uint32_t gateway_next_wake_seconds)
{
    if (configuration == NULL) return;
    if (communication_failed) tecla_led_off();
    tecla_led_finish_cycle();
#if defined(CONFIG_TECLA_NODE_KEEP_AWAKE_FOR_TESTS) && CONFIG_TECLA_NODE_KEEP_AWAKE_FOR_TESTS
    (void)gateway_next_wake_seconds;
    const uint32_t next_wake_seconds = s_gateway_directed_wake_seconds;
    if (communication_failed) {
        ESP_LOGW(TAG, "Sin respuesta del gateway; se conserva la cadencia de %lu s y el nodo sigue despierto",
            (unsigned long)next_wake_seconds);
    }
    ESP_LOGI(TAG, "Modo de prueba despierto: siguiente aviso de vida en %lu s, según el gateway",
        (unsigned long)next_wake_seconds);
#if defined(CONFIG_TECLA_NODE_LED_ACTUATOR) && CONFIG_TECLA_NODE_LED_ACTUATOR
    int64_t wait_us = (int64_t)next_wake_seconds * 1000000;
    if (!communication_failed) wait_us -= esp_timer_get_time() - s_led_cycle_started_us;
    if (wait_us < 1000) wait_us = (int64_t)next_wake_seconds * 1000000;
    TickType_t ticks = pdMS_TO_TICKS((uint32_t)((wait_us + 999) / 1000));
    vTaskDelay(ticks > 0 ? ticks : 1);
#else
    vTaskDelay(pdMS_TO_TICKS(next_wake_seconds * 1000U));
#endif
#elif defined(CONFIG_TECLA_NODE_TIMER_DEEP_SLEEP) && CONFIG_TECLA_NODE_TIMER_DEEP_SLEEP
    (void)gateway_next_wake_seconds;
    const uint32_t next_wake_seconds = s_gateway_directed_wake_seconds +
        tecla_node_sleep_jitter_seconds(esp_random(),
            CONFIG_TECLA_NODE_RETRY_JITTER_MAX_SECONDS);
    if (communication_failed) {
        ESP_LOGW(TAG, "Sin respuesta del gateway; se conserva su última cadencia guardada (%lu s; respaldo inicial %u s)",
            (unsigned long)s_gateway_directed_wake_seconds,
            (unsigned)TECLA_NODE_GATEWAY_WAKE_INITIAL_SECONDS);
    }
    if (s_battery_reading.percent_estimate <= 100U) {
        ESP_LOGI(TAG, "Ciclo terminado; cadencia %lu s (base gateway %lu s más variación; batería aproximada %u%%)",
            (unsigned long)next_wake_seconds,
            (unsigned long)s_gateway_directed_wake_seconds,
            (unsigned)s_battery_reading.percent_estimate);
    } else {
        ESP_LOGI(TAG, "Ciclo terminado; cadencia %lu s (base gateway %lu s más variación; batería sin lectura válida)",
             (unsigned long)next_wake_seconds,
             (unsigned long)s_gateway_directed_wake_seconds);
    }
    uint64_t sleep_us = (uint64_t)next_wake_seconds * UINT64_C(1000000);
#if defined(CONFIG_TECLA_NODE_LED_ACTUATOR) && CONFIG_TECLA_NODE_LED_ACTUATOR
    if (!communication_failed) {
        const int64_t elapsed = esp_timer_get_time() - s_led_cycle_started_us;
        /* Account for the LED pulse and work already done in this cycle. */
        sleep_us = elapsed > 0 && (uint64_t)elapsed < sleep_us
            ? sleep_us - (uint64_t)elapsed : sleep_us;
    }
#endif
    ESP_LOGI(TAG, "Temporizador de sueño: %llu ms", (unsigned long long)(sleep_us / 1000));
    tecla_led_prepare_sleep();
    ESP_ERROR_CHECK(esp_sleep_enable_timer_wakeup(sleep_us));
    esp_deep_sleep_start();
    ESP_LOGE(TAG, "La entrada a sueño profundo retornó; reiniciando por seguridad");
    esp_restart();
#else
    (void)configuration;
    (void)communication_failed;
    (void)gateway_next_wake_seconds;
#endif
}

/* Línea visible con la MAC propia de la placa (eFuse), para distinguir placas
 * iguales en el monitor. No depende de Wi-Fi. */
static void imprimir_placa(uint32_t firmware_node_id, bool id_guardado)
{
    uint8_t mac[6] = {0};
    if (esp_read_mac(mac, ESP_MAC_WIFI_STA) != ESP_OK) {
        ESP_LOGW(TAG, "========== PLACA: no se pudo leer la MAC ==========");
        return;
    }
    tecla_anuncio_capacidades_t anuncio = {0};
    tecla_capacidades_nodo_actuales(&anuncio);
    if (id_guardado) {
        ESP_LOGI(TAG, "========== PLACA: MAC %02X:%02X:%02X:%02X:%02X:%02X | ID guardado %lu | configuración TECLA_NODO_ID=%lu ==========",
                 mac[0], mac[1], mac[2], mac[3], mac[4], mac[5],
                 (unsigned long)firmware_node_id,
                 (unsigned long)anuncio.encabezado.id_nodo);
    } else {
        ESP_LOGI(TAG, "========== PLACA: MAC %02X:%02X:%02X:%02X:%02X:%02X | ID guardado: ninguno (provisional %lu) | configuración TECLA_NODO_ID=%lu ==========",
                 mac[0], mac[1], mac[2], mac[3], mac[4], mac[5],
                 (unsigned long)firmware_node_id,
                 (unsigned long)anuncio.encabezado.id_nodo);
    }
}

void app_main(void)
{
    tecla_led_init();
    ESP_ERROR_CHECK(tecla_configuracion_nvs_iniciar());

#if defined(CONFIG_TECLA_NODE_IDENTITY_CONSOLE) && CONFIG_TECLA_NODE_IDENTITY_CONSOLE
    const esp_err_t console_err = tecla_node_identity_console_start();
    if (console_err != ESP_OK) {
        ESP_LOGE(TAG, "No se pudo iniciar consola de provisioning local: %s",
                 esp_err_to_name(console_err));
    }
#endif

    uint32_t firmware_node_id = 0U;
    bool identidad_provisionada = false;
    const esp_err_t identidad_err =
        tecla_node_identity_nvs_load(&firmware_node_id, &identidad_provisionada);
    if (identidad_err != ESP_OK || !identidad_provisionada) {
#if defined(CONFIG_TECLA_NODE_ID_FROM_GATEWAY) && CONFIG_TECLA_NODE_ID_FROM_GATEWAY
        /* Sin ID grabado: la placa se identifica por su MAC. Usa un ID provisional
         * y adopta el que le asigne el gateway en su primera respuesta. */
        uint8_t mac_sta[6] = {0};
        if (esp_read_mac(mac_sta, ESP_MAC_WIFI_STA) != ESP_OK) {
            ESP_LOGE(TAG, "No se pudo leer la MAC de radio; nodo detenido en estado seguro");
            return;
        }
        firmware_node_id = tecla_node_identity_from_mac(mac_sta);
        ESP_LOGW(TAG, "Sin ID grabado (err=%s): ID provisional %lu tomado de la MAC " MACSTR "; el gateway asignará el definitivo",
                 esp_err_to_name(identidad_err), (unsigned long)firmware_node_id, MAC2STR(mac_sta));
#else
        ESP_LOGE(TAG, "UNPROVISIONED: firmware_node_id ausente o inválido (err=%s); nodo detenido en estado seguro",
                 esp_err_to_name(identidad_err));
        return;
#endif
    }
    ESP_LOGI(TAG, "Identidad técnica firmware_node_id=%lu cargada de NVS; no es el ID v2 legacy ni un ID SQL",
             (unsigned long)firmware_node_id);
    const bool id_guardado = identidad_err == ESP_OK && identidad_provisionada;
    imprimir_placa(firmware_node_id, id_guardado);

    bool gateway_wake_found = false;
    uint32_t stored_gateway_wake_seconds = 0U;
    const esp_err_t gateway_wake_err = tecla_node_gateway_wake_nvs_load(
        firmware_node_id, &stored_gateway_wake_seconds, &gateway_wake_found);
    if (gateway_wake_err == ESP_OK && gateway_wake_found) {
        s_gateway_directed_wake_seconds = stored_gateway_wake_seconds;
        ESP_LOGI(TAG, "Cadencia recibida del gateway recuperada de NVS: %lu s",
            (unsigned long)s_gateway_directed_wake_seconds);
    } else if (gateway_wake_err == ESP_OK) {
        ESP_LOGW(TAG, "Este nodo aún no ha recibido una cadencia del gateway; respaldo inicial: %u s",
            (unsigned)TECLA_NODE_GATEWAY_WAKE_INITIAL_SECONDS);
    } else {
        ESP_LOGW(TAG, "No se pudo recuperar la cadencia guardada (%s); respaldo inicial: %u s",
            esp_err_to_name(gateway_wake_err),
            (unsigned)TECLA_NODE_GATEWAY_WAKE_INITIAL_SECONDS);
    }

    tecla_configuracion_nodo_t configuracion_remota = {
        .intervalo_lectura_s = TECLA_NODE_GATEWAY_WAKE_INITIAL_SECONDS,
        .mascara_sensores_habilitados = TECLA_MASCARA_SENSORES_DISPONIBLES,
        .mascara_actuadores_habilitados = 0U,
        .estado_operativo = TECLA_NODO_OPERATIVO,
        .destinos_lectura = TECLA_DESTINO_PAGINA | TECLA_DESTINO_DIAGNOSTICO,
    };
    bool configuracion_guardada = false;
    ESP_ERROR_CHECK(tecla_configuracion_nvs_cargar(
        &configuracion_remota, TECLA_ID_NODO,
        TECLA_MASCARA_SENSORES_DISPONIBLES, 0U, &configuracion_guardada));
    ESP_LOGI(TAG, "Configuración %s; sensores habilitados 0x%02x, intervalo %u s, estado %u",
             configuracion_guardada ? "recuperada de NVS" : "predeterminada",
             (unsigned)configuracion_remota.mascara_sensores_habilitados,
             (unsigned)configuracion_remota.intervalo_lectura_s,
             (unsigned)configuracion_remota.estado_operativo);

#if defined(CONFIG_TECLA_NODE_KEEP_AWAKE_FOR_TESTS) && CONFIG_TECLA_NODE_KEEP_AWAKE_FOR_TESTS
    bool primer_ciclo = true;
    while (true) {
        if (!primer_ciclo) imprimir_placa(firmware_node_id, id_guardado);
        primer_ciclo = false;
#endif
#if defined(CONFIG_TECLA_NODE_LED_ACTUATOR) && CONFIG_TECLA_NODE_LED_ACTUATOR
    s_led_cycle_started_us = esp_timer_get_time();
#endif
#if defined(CONFIG_TECLA_NODE_BATTERY_DIVIDER_ENABLE) && \
    CONFIG_TECLA_NODE_BATTERY_DIVIDER_ENABLE
    esp_err_t battery_err = tecla_battery_adc_init();
    if (battery_err == ESP_OK) battery_err = tecla_battery_adc_read(&s_battery_reading);
    if (battery_err == ESP_OK && s_battery_reading.percent_estimate <= 100U) {
        ESP_LOGI(TAG, "Batería: %u mV; estimación lineal %u%% (aproximada; %u conversiones ADC válidas)",
            (unsigned)s_battery_reading.battery_millivolts,
            (unsigned)s_battery_reading.percent_estimate,
            (unsigned)s_battery_reading.valid_adc_samples);
    } else if (battery_err == ESP_OK) {
        ESP_LOGW(TAG, "Batería: promedio ADC equivalente a %u mV en %u conversiones; porcentaje fuera del rango válido",
            (unsigned)s_battery_reading.battery_millivolts,
            (unsigned)s_battery_reading.valid_adc_samples);
    } else {
        s_battery_reading.battery_millivolts = UINT16_MAX;
        s_battery_reading.percent_estimate = UINT8_MAX;
        s_battery_reading.valid_adc_samples = 0U;
        ESP_LOGW(TAG, "No se pudo medir batería (%s); se conserva cadencia configurada",
                 esp_err_to_name(battery_err));
    }
#else
    ESP_LOGI(TAG, "Medición de batería desactivada en menuconfig");
#endif

    bool radio_failed = false;
    uint32_t gateway_next_wake_seconds = 0U;
// Sin ESP-NOW, el nodo mide localmente y no inicia el ciclo de radio.
#if defined(CONFIG_TECLA_NODE_ESPNOW_ENABLE) && CONFIG_TECLA_NODE_ESPNOW_ENABLE
    const esp_err_t radio_start_err = tecla_node_wire_v3_radio_start(firmware_node_id);
    if (radio_start_err != ESP_OK) {
        ESP_LOGE(TAG, "No se pudo iniciar la comunicación por radio; no se mide sin instrucción del gateway: %s",
                 esp_err_to_name(radio_start_err));
        terminar_ciclo_nodo(&configuracion_remota, true, 0U);
        return;
    }
    uint8_t mac_sta[6] = {0U};
    const esp_err_t mac_err = esp_wifi_get_mac(WIFI_IF_STA, mac_sta);
    if (mac_err == ESP_OK) {
        ESP_LOGI(TAG, "MAC STA para registro de transporte: %02X:%02X:%02X:%02X:%02X:%02X",
                 (unsigned)mac_sta[0], (unsigned)mac_sta[1], (unsigned)mac_sta[2],
                 (unsigned)mac_sta[3], (unsigned)mac_sta[4], (unsigned)mac_sta[5]);
    } else {
        ESP_LOGW(TAG, "No se pudo leer la MAC STA del nodo (%s)",
                 esp_err_to_name(mac_err));
    }
    bool sample_requested = false;
    uint32_t wake_seq = 0U;
    const esp_err_t rendezvous_err = tecla_node_wire_v3_radio_rendezvous(
        &configuracion_remota, &s_battery_reading, &sample_requested,
        &wake_seq, &gateway_next_wake_seconds);
    if (rendezvous_err != ESP_OK) {
        ESP_LOGE(TAG, "No hubo respuesta válida del gateway durante la ventana de gestión: %s",
                 esp_err_to_name(rendezvous_err));
        terminar_ciclo_nodo(&configuracion_remota, true, 0U);
#if defined(CONFIG_TECLA_NODE_KEEP_AWAKE_FOR_TESTS) && CONFIG_TECLA_NODE_KEEP_AWAKE_FOR_TESTS
        continue;
#else
        return;
#endif
    }
    if (gateway_next_wake_seconds < TECLA_NODE_GATEWAY_WAKE_MIN_SECONDS ||
        gateway_next_wake_seconds > TECLA_NODE_GATEWAY_WAKE_MAX_SECONDS) {
        ESP_LOGE(TAG, "El gateway respondió con una cadencia fuera de rango (%lu s); se conserva la anterior",
            (unsigned long)gateway_next_wake_seconds);
        terminar_ciclo_nodo(&configuracion_remota, true, 0U);
#if defined(CONFIG_TECLA_NODE_KEEP_AWAKE_FOR_TESTS) && CONFIG_TECLA_NODE_KEEP_AWAKE_FOR_TESTS
        continue;
#else
        return;
#endif
    }
    s_gateway_directed_wake_seconds = gateway_next_wake_seconds;
    if (!gateway_wake_found ||
        stored_gateway_wake_seconds != gateway_next_wake_seconds) {
        const esp_err_t gateway_wake_save_err = tecla_node_gateway_wake_nvs_save(
            firmware_node_id, gateway_next_wake_seconds);
        if (gateway_wake_save_err == ESP_OK) {
            stored_gateway_wake_seconds = gateway_next_wake_seconds;
            gateway_wake_found = true;
            ESP_LOGI(TAG, "Nueva cadencia del gateway guardada en NVS: %lu s",
                (unsigned long)s_gateway_directed_wake_seconds);
        } else {
            ESP_LOGW(TAG, "Cadencia activa hasta reinicio, pero no se guardó en NVS (%s)",
                esp_err_to_name(gateway_wake_save_err));
        }
    } else {
        ESP_LOGD(TAG, "Cadencia del gateway sin cambios; se evita escribir NVS otra vez");
    }
    if (!sample_requested) {
        if (configuracion_remota.estado_operativo != TECLA_NODO_OPERATIVO) tecla_led_off();
        ESP_LOGI(TAG, "El gateway confirmó que no toca tomar una lectura en este despertar");
        terminar_ciclo_nodo(&configuracion_remota, false,
                             gateway_next_wake_seconds);
#if defined(CONFIG_TECLA_NODE_KEEP_AWAKE_FOR_TESTS) && CONFIG_TECLA_NODE_KEEP_AWAKE_FOR_TESTS
        continue;
#else
        return;
#endif
    }
#endif

    tecla_anuncio_capacidades_t anuncio = {0};
    tecla_capacidades_nodo_actuales(&anuncio);
    ESP_LOGI(TAG, "Selector heredado TECLA_NODO_ID=%lu; descriptor local v%u; sensores disponibles %u",
             (unsigned long)anuncio.encabezado.id_nodo,
             (unsigned)anuncio.encabezado.version_protocolo,
             (unsigned)anuncio.cantidad_sensores);
    for (uint8_t indice = 0; indice < anuncio.cantidad_sensores; indice++) {
        ESP_LOGI(TAG, "Sensor disponible ID %u", (unsigned)anuncio.sensores[indice]);
    }

    const tecla_configuracion_modo_t configuracion =
        tecla_configuracion_modo_actual();
    ESP_LOGI(TAG, "Modo %d; recepción de otros nodos: %s",
             configuracion.modo,
             configuracion.recibir_telemetria_de_otros_nodos ? "sí" : "no");

    ESP_ERROR_CHECK(tecla_inicializar_sensores_config(&configuracion_remota));

    tecla_resultado_sensores_t resultado = {0};
    ESP_ERROR_CHECK(tecla_leer_sensores(&resultado, &configuracion_remota));
    tecla_led_evaluate(&resultado, configuracion_remota.estado_operativo == TECLA_NODO_OPERATIVO);
    ESP_LOGI(TAG, "Nodo inicializado; lecturas preparadas: %u", (unsigned) resultado.cantidad);
    for (size_t indice = 0U; indice < resultado.cantidad; ++indice) {
        const tecla_lectura_t *lectura = &resultado.lecturas[indice];
        ESP_LOGI(TAG, "Lectura %u: sensor_id=%u, %s, estado=%s, valor=%.3f",
                 (unsigned)(indice + 1U), (unsigned)lectura->id_sensor,
                 nombre_tipo_lectura(lectura->tipo_valor),
                 nombre_estado_lectura(lectura->estado), (double)lectura->valor);
    }
#if defined(CONFIG_TECLA_NODE_ESPNOW_ENABLE) && CONFIG_TECLA_NODE_ESPNOW_ENABLE
    const esp_err_t radio_err = tecla_node_wire_v3_radio_send_sample(
        &configuracion_remota, &resultado, wake_seq, &s_battery_reading);
    if (radio_err != ESP_OK) {
        ESP_LOGE(TAG, "Muestra v3 sin ACK de aplicación confirmado: %s",
                 esp_err_to_name(radio_err));
        radio_failed = true;
    }
#endif
    terminar_ciclo_nodo(&configuracion_remota, radio_failed,
                         gateway_next_wake_seconds);
#if defined(CONFIG_TECLA_NODE_KEEP_AWAKE_FOR_TESTS) && CONFIG_TECLA_NODE_KEEP_AWAKE_FOR_TESTS
    }
#endif
}
