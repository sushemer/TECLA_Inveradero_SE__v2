#include "lectura_sensores.h"

#include <math.h>
#include <stdio.h>

#include "dht.h"
#include "esp_attr.h"
#include "esp_log.h"

#include "../configuracion/configuracion_sensores.h"
#include "veml7700.h"
#include "sensor_validation.h"
#include "ads1115.h"
#include "soil_moisture_estimator.h"
#include "sen0193_pulldown.h"

#ifndef CONFIG_TECLA_NODE_SEN0193_SAMPLE_COUNT
#define CONFIG_TECLA_NODE_SEN0193_SAMPLE_COUNT 5
#endif

#if CONFIG_TECLA_NODE_SEN0193_SAMPLE_COUNT < 3 || \
    CONFIG_TECLA_NODE_SEN0193_SAMPLE_COUNT > 16
#error "Las conversiones SEN0193 por despertar deben estar entre 3 y 16"
#endif

#ifndef CONFIG_TECLA_NODE_SEN0193_STATE_PERSISTENCE_CYCLES
#define CONFIG_TECLA_NODE_SEN0193_STATE_PERSISTENCE_CYCLES 2
#endif

static const char *ETIQUETA = "sensores";
#define TECLA_SEN0193_VALOR_INVALIDO (-1.0f)
#if TECLA_NODE_HAS_SEN0193
static esp_err_t s_estado_ads1115 = ESP_ERR_INVALID_STATE;
static RTC_DATA_ATTR uint32_t s_ciclo_sen0193;

typedef enum {
    SEN0193_ESTADO_DESCONOCIDO = 0,
    SEN0193_ESTADO_LOW_WITH_47K,
    SEN0193_ESTADO_ANALOG_SIGNAL,
    SEN0193_ESTADO_AMBIGUOUS,
} sen0193_estado_electrico_t;

typedef struct {
    sen0193_estado_electrico_t estable;
    sen0193_estado_electrico_t candidato_pendiente;
    uint8_t ciclos_pendientes;
} sen0193_estado_canal_t;

static RTC_DATA_ATTR sen0193_estado_canal_t
    s_estado_canales_ads[TECLA_ADS1115_CHANNEL_COUNT];

static const bool s_pull_down_47k_por_canal[TECLA_ADS1115_CHANNEL_COUNT] = {
    CONFIG_TECLA_NODE_ADS1115_A0_PULLDOWN_47K,
    CONFIG_TECLA_NODE_ADS1115_A1_PULLDOWN_47K,
    CONFIG_TECLA_NODE_ADS1115_A2_PULLDOWN_47K,
    CONFIG_TECLA_NODE_ADS1115_A3_PULLDOWN_47K,
};

/* Pull-down del canal: el valor en Ω es común; cada canal declara si lo tiene. */
static tecla_sen0193_pulldown_t sen0193_modelo_canal(uint8_t channel)
{
    return (tecla_sen0193_pulldown_t){
        .pulldown_ohms = s_pull_down_47k_por_canal[channel]
            ? (uint32_t)CONFIG_TECLA_NODE_SEN0193_PULLDOWN_OHMS : 0U,
        .rs_base_ohms = (uint32_t)CONFIG_TECLA_NODE_SEN0193_RS_BASE_OHMS,
        .rs_slope_milliohm_per_mv =
            (uint32_t)CONFIG_TECLA_NODE_SEN0193_RS_SLOPE_MILLIOHM_PER_MV,
    };
}

static const uint16_t s_sen0193_seco_mv_por_canal[TECLA_ADS1115_CHANNEL_COUNT] = {
    CONFIG_TECLA_NODE_SEN0193_A0_DRY_MILLIVOLTS,
    CONFIG_TECLA_NODE_SEN0193_A1_DRY_MILLIVOLTS,
    CONFIG_TECLA_NODE_SEN0193_A2_DRY_MILLIVOLTS,
    CONFIG_TECLA_NODE_SEN0193_A3_DRY_MILLIVOLTS,
};

static const uint16_t s_sen0193_mojado_mv_por_canal[TECLA_ADS1115_CHANNEL_COUNT] = {
    CONFIG_TECLA_NODE_SEN0193_A0_WET_MILLIVOLTS,
    CONFIG_TECLA_NODE_SEN0193_A1_WET_MILLIVOLTS,
    CONFIG_TECLA_NODE_SEN0193_A2_WET_MILLIVOLTS,
    CONFIG_TECLA_NODE_SEN0193_A3_WET_MILLIVOLTS,
};

static const bool s_presencia_validada_por_canal[TECLA_ADS1115_CHANNEL_COUNT] = {
    CONFIG_TECLA_NODE_SEN0193_A0_PRESENCE_VALIDATED,
    CONFIG_TECLA_NODE_SEN0193_A1_PRESENCE_VALIDATED,
    CONFIG_TECLA_NODE_SEN0193_A2_PRESENCE_VALIDATED,
    CONFIG_TECLA_NODE_SEN0193_A3_PRESENCE_VALIDATED,
};

static const char *sen0193_nombre_estado(sen0193_estado_electrico_t state)
{
    switch (state) {
    case SEN0193_ESTADO_LOW_WITH_47K: return "LOW_WITH_47K";
    case SEN0193_ESTADO_ANALOG_SIGNAL: return "ANALOG_SIGNAL";
    case SEN0193_ESTADO_AMBIGUOUS: return "AMBIGUOUS";
    case SEN0193_ESTADO_DESCONOCIDO:
    default: return "UNKNOWN";
    }
}

static const char *sen0193_indicio_conexion(
    uint8_t channel, sen0193_estado_electrico_t stable_state)
{
    if (!s_pull_down_47k_por_canal[channel])
        return "NO_DETERMINADO_SIN_PULLDOWN_47K";

    switch (stable_state) {
    case SEN0193_ESTADO_LOW_WITH_47K:
        return "PROBABLEMENTE_DESCONECTADO";
    case SEN0193_ESTADO_ANALOG_SIGNAL:
        return "PROBABLEMENTE_CONECTADO";
    case SEN0193_ESTADO_AMBIGUOUS:
        return "AMBIGUO";
    case SEN0193_ESTADO_DESCONOCIDO:
    default:
        return "SIN_CONFIRMAR";
    }
}

static sen0193_estado_electrico_t sen0193_clasificar_candidato(
    uint8_t channel, float median_mv)
{
    const sen0193_estado_canal_t *previous = &s_estado_canales_ads[channel];
    const float low_max_mv = (float)CONFIG_TECLA_NODE_SEN0193_LOW_MAX_MILLIVOLTS;
    const float analog_min_mv = (float)CONFIG_TECLA_NODE_SEN0193_ANALOG_MIN_MILLIVOLTS;
    const float hysteresis_mv =
        (float)CONFIG_TECLA_NODE_SEN0193_CLASSIFIER_HYSTERESIS_MILLIVOLTS;
    const bool pull_down_47k = s_pull_down_47k_por_canal[channel];

    if (previous->estable == SEN0193_ESTADO_LOW_WITH_47K && pull_down_47k &&
        median_mv <= low_max_mv + hysteresis_mv)
        return SEN0193_ESTADO_LOW_WITH_47K;
    if (previous->estable == SEN0193_ESTADO_ANALOG_SIGNAL &&
        median_mv >= analog_min_mv - hysteresis_mv)
        return SEN0193_ESTADO_ANALOG_SIGNAL;
    if (pull_down_47k && median_mv <= low_max_mv)
        return SEN0193_ESTADO_LOW_WITH_47K;
    if (median_mv >= analog_min_mv)
        return SEN0193_ESTADO_ANALOG_SIGNAL;
    return SEN0193_ESTADO_AMBIGUOUS;
}

static void sen0193_validar_estado_persistido(uint8_t channel)
{
    sen0193_estado_canal_t *state = &s_estado_canales_ads[channel];
    const bool stable_valid = state->estable == SEN0193_ESTADO_DESCONOCIDO ||
        state->estable == SEN0193_ESTADO_LOW_WITH_47K ||
        state->estable == SEN0193_ESTADO_ANALOG_SIGNAL ||
        state->estable == SEN0193_ESTADO_AMBIGUOUS;
    const bool pending_valid =
        (state->candidato_pendiente == SEN0193_ESTADO_DESCONOCIDO ||
         state->candidato_pendiente == SEN0193_ESTADO_LOW_WITH_47K ||
         state->candidato_pendiente == SEN0193_ESTADO_ANALOG_SIGNAL ||
         state->candidato_pendiente == SEN0193_ESTADO_AMBIGUOUS) &&
        ((state->ciclos_pendientes == 0U &&
          state->candidato_pendiente == SEN0193_ESTADO_DESCONOCIDO) ||
         (state->ciclos_pendientes > 0U &&
          state->candidato_pendiente != SEN0193_ESTADO_DESCONOCIDO &&
          state->ciclos_pendientes <
              CONFIG_TECLA_NODE_SEN0193_STATE_PERSISTENCE_CYCLES));
    if (!stable_valid || !pending_valid) *state = (sen0193_estado_canal_t){0};
}

static void sen0193_cancelar_persistencia_pendiente(uint8_t channel)
{
    s_estado_canales_ads[channel].candidato_pendiente =
        SEN0193_ESTADO_DESCONOCIDO;
    s_estado_canales_ads[channel].ciclos_pendientes = 0U;
}

static sen0193_estado_electrico_t sen0193_actualizar_estado(
    uint8_t channel, sen0193_estado_electrico_t candidate)
{
    sen0193_estado_canal_t *state = &s_estado_canales_ads[channel];
    if (candidate == state->estable) {
        state->candidato_pendiente = SEN0193_ESTADO_DESCONOCIDO;
        state->ciclos_pendientes = 0U;
        return state->estable;
    }

    if (candidate != state->candidato_pendiente) {
        state->candidato_pendiente = candidate;
        state->ciclos_pendientes = 1U;
    } else if (state->ciclos_pendientes < UINT8_MAX) {
        ++state->ciclos_pendientes;
    }

    if (state->ciclos_pendientes >=
        CONFIG_TECLA_NODE_SEN0193_STATE_PERSISTENCE_CYCLES) {
        state->estable = candidate;
        state->candidato_pendiente = SEN0193_ESTADO_DESCONOCIDO;
        state->ciclos_pendientes = 0U;
        return state->estable;
    }
    return SEN0193_ESTADO_AMBIGUOUS;
}

static const char *sen0193_motivo_estado(
    uint8_t channel, sen0193_estado_electrico_t candidate,
    uint8_t pending_cycles)
{
    if (pending_cycles > 0U)
        return "candidato aun no confirmado por persistencia";
    if (!s_pull_down_47k_por_canal[channel])
        return "pull-down 47k no declarado; no se infiere presencia fisica";
    switch (candidate) {
    case SEN0193_ESTADO_LOW_WITH_47K:
        return "senal baja compatible con entrada vacia con pull-down 47k";
    case SEN0193_ESTADO_ANALOG_SIGNAL:
        return "senal sobre umbral configurado; indicio, no valida el estado del sensor";
    case SEN0193_ESTADO_AMBIGUOUS:
        return "mediana entre umbrales; conexion sin confirmar";
    case SEN0193_ESTADO_DESCONOCIDO:
    default:
        return "estado aun no establecido";
    }
}

static void sen0193_formatear_muestras(
    const tecla_ads1115_sample_set_t *samples, char *buffer, size_t capacity)
{
    if (capacity == 0U) return;
    size_t used = (size_t)snprintf(buffer, capacity, "[");
    for (uint8_t i = 0U; i < samples->sample_count && used < capacity; ++i) {
        const int written = snprintf(buffer + used, capacity - used, "%s%d",
            i == 0U ? "" : ",", (int)samples->raw_counts[i]);
        if (written < 0) break;
        used += (size_t)written;
    }
    if (used < capacity)
        (void)snprintf(buffer + used, capacity - used, "]");
    else
        buffer[capacity - 1U] = '\0';
}
#endif
#if TECLA_NODE_HAS_VEML7700
static esp_err_t s_estado_luz = ESP_ERR_INVALID_STATE;
#endif

static void agregar_lectura(tecla_resultado_sensores_t *resultado,
                            uint8_t id_sensor,
                            uint8_t tipo_valor,
                            uint8_t estado,
                            float valor)
{
    if (resultado->cantidad >= TECLA_MAX_LECTURAS) return;
    tecla_lectura_t *lectura = &resultado->lecturas[resultado->cantidad++];
    lectura->id_sensor = id_sensor;
    lectura->tipo_valor = tipo_valor;
    lectura->estado = estado;
    lectura->reservado = 0U;
    lectura->valor = valor;
}

#if TECLA_NODE_HAS_SEN0193
static void agregar_estado_sen0193(tecla_resultado_sensores_t *resultado,
                                   uint8_t id_sensor,
                                   uint8_t estado,
                                   float porcentaje)
{
    const bool porcentaje_valido = estado == TECLA_ESTADO_SENSOR_FUNCIONANDO;
    agregar_lectura(resultado, id_sensor,
        TECLA_TIPO_VALOR_HUMEDAD_SUELO, estado,
        porcentaje_valido ? porcentaje : TECLA_SEN0193_VALOR_INVALIDO);
}

static bool agregar_diagnostico_sen0193_mv(
    tecla_resultado_sensores_t *resultado, uint8_t id_sensor,
    uint8_t estado, float millivolts)
{
    if (resultado == NULL || resultado->cantidad >= TECLA_MAX_LECTURAS ||
        !tecla_medicion_es_plausible(
            TECLA_TIPO_VALOR_DIAGNOSTICO_MILLIVOLTS, millivolts))
        return false;
    agregar_lectura(resultado, id_sensor,
        TECLA_TIPO_VALOR_DIAGNOSTICO_MILLIVOLTS, estado, millivolts);
    return true;
}
#endif

esp_err_t tecla_inicializar_sensores(void)
{
    const tecla_configuracion_nodo_t all_available = {
        .mascara_sensores_habilitados = TECLA_MASCARA_SENSORES_DISPONIBLES,
        .estado_operativo = TECLA_NODO_OPERATIVO,
    };
    return tecla_inicializar_sensores_config(&all_available);
}

esp_err_t tecla_inicializar_sensores_config(
    const tecla_configuracion_nodo_t *configuracion)
{
    if (configuracion == NULL) return ESP_ERR_INVALID_ARG;
#if TECLA_NODE_HAS_VEML7700
    if ((configuracion->mascara_sensores_habilitados &
         TECLA_MASCARA_SENSOR(TECLA_ID_SENSOR_LUZ)) != 0U &&
        (configuracion->estado_operativo == TECLA_NODO_OPERATIVO ||
         configuracion->estado_operativo == TECLA_NODO_EN_MANTENIMIENTO)) {
        s_estado_luz = tecla_veml7700_iniciar();
    } else {
        s_estado_luz = ESP_ERR_INVALID_STATE;
    }
#endif
#if TECLA_NODE_HAS_SEN0193
    const uint8_t soil_sensor_ids[] = {
        TECLA_ID_SENSOR_SEN0193_1, TECLA_ID_SENSOR_SEN0193_2,
        TECLA_ID_SENSOR_SEN0193_3, TECLA_ID_SENSOR_SEN0193_4,
    };
    bool any_soil_sensor_enabled = false;
    for (size_t i = 0U; i < sizeof(soil_sensor_ids) / sizeof(soil_sensor_ids[0]); ++i)
        if ((configuracion->mascara_sensores_habilitados &
             TECLA_MASCARA_SENSOR(soil_sensor_ids[i])) != 0U)
            any_soil_sensor_enabled = true;
    if (any_soil_sensor_enabled &&
        (configuracion->estado_operativo == TECLA_NODO_OPERATIVO ||
         configuracion->estado_operativo == TECLA_NODO_EN_MANTENIMIENTO))
        s_estado_ads1115 = tecla_ads1115_iniciar();
    else
        s_estado_ads1115 = ESP_ERR_INVALID_STATE;
#endif
    return ESP_OK;
}

esp_err_t tecla_leer_sensores(
    tecla_resultado_sensores_t *resultado,
    const tecla_configuracion_nodo_t *configuracion)
{
    if (resultado == NULL || configuracion == NULL) return ESP_ERR_INVALID_ARG;
    resultado->cantidad = 0U;
    if (configuracion->estado_operativo != TECLA_NODO_OPERATIVO &&
        configuracion->estado_operativo != TECLA_NODO_EN_MANTENIMIENTO) {
#if TECLA_NODE_HAS_SEN0193
        for (size_t channel = 0U; channel < TECLA_ADS1115_CHANNEL_COUNT; ++channel)
            s_estado_canales_ads[channel] = (sen0193_estado_canal_t){0};
#endif
        return ESP_OK;
    }

#if TECLA_NODE_HAS_DHT22
    if ((configuracion->mascara_sensores_habilitados &
         TECLA_MASCARA_SENSOR(TECLA_ID_SENSOR_DHT22)) != 0U) {
        float humedad = NAN;
        float temperatura = NAN;
        const esp_err_t estado = dht_read_float_data(
            DHT_TYPE_AM2301, TECLA_GPIO_DHT22, &humedad, &temperatura);
        const bool lectura_valida = estado == ESP_OK &&
            tecla_medicion_es_plausible(TECLA_TIPO_VALOR_TEMPERATURA, temperatura) &&
            tecla_medicion_es_plausible(TECLA_TIPO_VALOR_HUMEDAD, humedad);
        const uint8_t estado_sensor = lectura_valida
            ? TECLA_ESTADO_SENSOR_FUNCIONANDO
            : TECLA_ESTADO_SENSOR_LECTURA_INVALIDA;
        agregar_lectura(resultado, TECLA_ID_SENSOR_DHT22,
                        TECLA_TIPO_VALOR_TEMPERATURA, estado_sensor,
                        lectura_valida ? temperatura : NAN);
        agregar_lectura(resultado, TECLA_ID_SENSOR_DHT22,
                        TECLA_TIPO_VALOR_HUMEDAD, estado_sensor,
                        lectura_valida ? humedad : NAN);
    }
#endif

#if TECLA_NODE_HAS_VEML7700
    if ((configuracion->mascara_sensores_habilitados &
         TECLA_MASCARA_SENSOR(TECLA_ID_SENSOR_LUZ)) != 0U) {
        float lux = NAN;
        const esp_err_t estado = s_estado_luz == ESP_OK
            ? tecla_veml7700_leer_lux(&lux)
            : s_estado_luz;
        const bool lectura_valida = estado == ESP_OK &&
            tecla_medicion_es_plausible(TECLA_TIPO_VALOR_LUZ, lux);
        agregar_lectura(resultado, TECLA_ID_SENSOR_LUZ, TECLA_TIPO_VALOR_LUZ,
                        lectura_valida ? TECLA_ESTADO_SENSOR_FUNCIONANDO
                                       : TECLA_ESTADO_SENSOR_ERROR,
                        lectura_valida ? lux : NAN);
        if (!lectura_valida) {
            ESP_LOGW(ETIQUETA, "No se pudo leer el VEML7700: %s",
                     esp_err_to_name(estado));
        }
    }
#endif

#if TECLA_NODE_HAS_SEN0193
    ++s_ciclo_sen0193;
    const uint8_t ids_suelo[] = {
        TECLA_ID_SENSOR_SEN0193_1, TECLA_ID_SENSOR_SEN0193_2,
        TECLA_ID_SENSOR_SEN0193_3, TECLA_ID_SENSOR_SEN0193_4,
    };
    const uint8_t canales_ads1115[] = {
        TECLA_CANAL_ADS1115_SENSOR_1, TECLA_CANAL_ADS1115_SENSOR_2,
        TECLA_CANAL_ADS1115_SENSOR_3, TECLA_CANAL_ADS1115_SENSOR_4,
    };
    for (size_t indice = 0; indice < sizeof(ids_suelo) / sizeof(ids_suelo[0]); indice++) {
        if ((configuracion->mascara_sensores_habilitados &
             TECLA_MASCARA_SENSOR(ids_suelo[indice])) != 0U) {
            const uint8_t channel = canales_ads1115[indice];
            tecla_ads1115_sample_set_t samples = {
                .channel = channel,
                .requested_count = CONFIG_TECLA_NODE_SEN0193_SAMPLE_COUNT,
            };
            char raw_counts[160] = {0};
            const esp_err_t acquisition = s_estado_ads1115 == ESP_OK
                ? tecla_ads1115_leer_muestras(channel,
                    (uint8_t)CONFIG_TECLA_NODE_SEN0193_SAMPLE_COUNT, &samples)
                : s_estado_ads1115;
            sen0193_formatear_muestras(&samples, raw_counts, sizeof(raw_counts));

            if (acquisition != ESP_OK) {
                sen0193_cancelar_persistencia_pendiente(channel);
                const char *error_kind = acquisition == ESP_ERR_TIMEOUT
                    ? "CONVERSION_TIMEOUT"
                    : acquisition == ESP_ERR_INVALID_RESPONSE
                        ? "ADC_DATA_ERROR" : "I2C_ERROR";
                agregar_estado_sen0193(resultado, ids_suelo[indice],
                    TECLA_ESTADO_SENSOR_ERROR, 0.0f);
                ESP_LOGE(ETIQUETA,
                    "cycle=%lu channel=A%u raw_counts=%s samples=%u/%u state=%s reason=%s err=%s telemetry=ERROR value=-1 (sentinel; no es humedad); no se clasifica como voltaje bajo ni sonda desconectada",
                    (unsigned long)s_ciclo_sen0193, (unsigned)channel,
                    raw_counts, (unsigned)samples.sample_count,
                    (unsigned)samples.requested_count, error_kind,
                    error_kind, esp_err_to_name(acquisition));
                continue;
            }

            const float median_mv = samples.median_millivolts;
            const bool supply_range_valid =
                samples.maximum_millivolts <=
                    (float)CONFIG_TECLA_NODE_ADS1115_SUPPLY_MILLIVOLTS;
            if (!supply_range_valid) {
                sen0193_cancelar_persistencia_pendiente(channel);
                agregar_estado_sen0193(resultado, ids_suelo[indice],
                    TECLA_ESTADO_SENSOR_LECTURA_INVALIDA, 0.0f);
                const bool diagnostic_sent = agregar_diagnostico_sen0193_mv(
                    resultado, ids_suelo[indice],
                    TECLA_ESTADO_SENSOR_LECTURA_INVALIDA, median_mv);
                ESP_LOGE(ETIQUETA,
                    "cycle=%lu channel=A%u raw_counts=%s median_mV=%.2f range_mV=%.2f..%.2f state=OUT_OF_SUPPLY_RANGE reason=una muestra supera la alimentacion configurada de %u mV; telemetry=LECTURA_INVALIDA value=-1 (sentinel; no es humedad) + diagnostic_mV=%.2f gateway_local_only=%s; no es error I2C",
                    (unsigned long)s_ciclo_sen0193, (unsigned)channel,
                    raw_counts, median_mv, samples.minimum_millivolts,
                    samples.maximum_millivolts,
                    (unsigned)CONFIG_TECLA_NODE_ADS1115_SUPPLY_MILLIVOLTS,
                    median_mv, diagnostic_sent ? "yes" : "no_capacity");
                continue;
            }

            sen0193_validar_estado_persistido(channel);
            const sen0193_estado_electrico_t candidate =
                sen0193_clasificar_candidato(channel, median_mv);
            const sen0193_estado_electrico_t electrical_state =
                sen0193_actualizar_estado(channel, candidate);
            const sen0193_estado_canal_t *persist = &s_estado_canales_ads[channel];
            const bool calibrated =
                s_sen0193_seco_mv_por_canal[channel] >
                    s_sen0193_mojado_mv_por_canal[channel] &&
                s_sen0193_mojado_mv_por_canal[channel] > 0U;
            /* El % y su validez se calculan sobre la Voc estimada (sin el
             * pull-down); la detección de sonda sigue usando los mV medidos. */
            const tecla_sen0193_pulldown_t modelo = sen0193_modelo_canal(channel);
            float voc_mv = -1.0f;
            const bool voc_valida =
                tecla_sen0193_voc_desde_medido(&modelo, median_mv, &voc_mv);
            float seco_efectivo_mv = (float)s_sen0193_seco_mv_por_canal[channel];
            float mojado_efectivo_mv = (float)s_sen0193_mojado_mv_por_canal[channel];
            (void)tecla_sen0193_medido_desde_voc(&modelo,
                (float)s_sen0193_seco_mv_por_canal[channel], &seco_efectivo_mv);
            (void)tecla_sen0193_medido_desde_voc(&modelo,
                (float)s_sen0193_mojado_mv_por_canal[channel], &mojado_efectivo_mv);
            float percent = 0.0f;
            const bool soil_percent_enabled =
                s_pull_down_47k_por_canal[channel] && voc_valida &&
                tecla_sen0193_porcentaje_validado(voc_mv,
                    s_sen0193_seco_mv_por_canal[channel],
                    s_sen0193_mojado_mv_por_canal[channel],
                    CONFIG_TECLA_NODE_SEN0193_DRY_MARGIN_MILLIVOLTS,
                    CONFIG_TECLA_NODE_SEN0193_WET_MARGIN_MILLIVOLTS,
                    s_presencia_validada_por_canal[channel],
                    electrical_state == SEN0193_ESTADO_ANALOG_SIGNAL,
                    &percent);
            /* Voc por debajo de mojado − margen: sin sonda o entrada flotante. */
            const bool sin_sonda_por_voc = calibrated && voc_valida &&
                voc_mv < (float)s_sen0193_mojado_mv_por_canal[channel] -
                    (float)CONFIG_TECLA_NODE_SEN0193_WET_MARGIN_MILLIVOLTS;
            uint8_t telemetry_health = TECLA_ESTADO_SENSOR_LECTURA_INVALIDA;
            float telemetry_value = TECLA_SEN0193_VALOR_INVALIDO;
            if (soil_percent_enabled) {
                telemetry_health = TECLA_ESTADO_SENSOR_FUNCIONANDO;
                telemetry_value = percent;
            } else if (sin_sonda_por_voc) {
                telemetry_health = TECLA_ESTADO_SENSOR_DESCONECTADO;
            } else if (s_pull_down_47k_por_canal[channel] &&
                s_presencia_validada_por_canal[channel] &&
                electrical_state == SEN0193_ESTADO_LOW_WITH_47K) {
                telemetry_health = TECLA_ESTADO_SENSOR_DESCONECTADO;
            }
            agregar_estado_sen0193(resultado, ids_suelo[indice],
                telemetry_health, telemetry_value);
            const bool diagnostic_sent = telemetry_health !=
                    TECLA_ESTADO_SENSOR_FUNCIONANDO &&
                agregar_diagnostico_sen0193_mv(resultado,
                    ids_suelo[indice], telemetry_health, median_mv);

            const char *reason = sen0193_motivo_estado(channel, candidate,
                persist->ciclos_pendientes);
            const char *connection_hint = sen0193_indicio_conexion(
                channel, electrical_state);
            const char *report_reason = !s_pull_down_47k_por_canal[channel]
                ? "pull_down_47k_not_configured"
                : !calibrated
                ? "per_channel_calibration_missing"
                : !s_presencia_validada_por_canal[channel]
                    ? "calibration_presence_not_confirmed"
                    : electrical_state != SEN0193_ESTADO_ANALOG_SIGNAL
                        ? "electrical_state_not_stable_analog"
                        : !voc_valida
                        ? "pulldown_compensation_invalid"
                        : sin_sonda_por_voc
                            ? "no_probe_or_floating_input"
                            : voc_mv > (float)s_sen0193_seco_mv_por_canal[channel] +
                                (float)CONFIG_TECLA_NODE_SEN0193_DRY_MARGIN_MILLIVOLTS
                                ? "above_calibrated_dry_endpoint"
                                : "percentage_validation_failed";
            if (soil_percent_enabled) {
                ESP_LOGI(ETIQUETA,
                    "cycle=%lu channel=A%u discarded_mux=%s raw_counts=%s samples=%u/%u median_mV=%.2f range_mV=%.2f..%.2f voc_mV=%.2f calib_voc_mV=%u/%u effective_with_R_mV=%.0f/%.0f pulldown_ohms=%lu connection_hint=%s state=%s stable=%s candidate=%s persistence=%u/%u pull_down_47k=%s reason=\"%s\" report=soil_percent percent=%.2f telemetry_health=%u telemetry_value=%.2f",
                    (unsigned long)s_ciclo_sen0193, (unsigned)channel,
                    samples.mux_change_discarded ? "yes" : "no",
                    raw_counts, (unsigned)samples.sample_count,
                    (unsigned)samples.requested_count, median_mv,
                    samples.minimum_millivolts,
                    samples.maximum_millivolts,
                    voc_mv,
                    (unsigned)s_sen0193_seco_mv_por_canal[channel],
                    (unsigned)s_sen0193_mojado_mv_por_canal[channel],
                    seco_efectivo_mv, mojado_efectivo_mv,
                    (unsigned long)modelo.pulldown_ohms,
                    connection_hint,
                    sen0193_nombre_estado(electrical_state),
                    sen0193_nombre_estado(persist->estable),
                    sen0193_nombre_estado(candidate),
                    (unsigned)persist->ciclos_pendientes,
                    (unsigned)CONFIG_TECLA_NODE_SEN0193_STATE_PERSISTENCE_CYCLES,
                    s_pull_down_47k_por_canal[channel] ? "configured" : "not_configured",
                    reason, percent, (unsigned)telemetry_health, telemetry_value);
            } else {
                ESP_LOGW(ETIQUETA,
                    "cycle=%lu channel=A%u discarded_mux=%s raw_counts=%s samples=%u/%u median_mV=%.2f range_mV=%.2f..%.2f voc_mV=%.2f calib_voc_mV=%u/%u effective_with_R_mV=%.0f/%.0f pulldown_ohms=%lu connection_hint=%s state=%s stable=%s candidate=%s persistence=%u/%u pull_down_47k=%s reason=\"%s\" report=%s percent=not_sent telemetry_health=%u telemetry_value=-1 (sentinel; no es humedad) diagnostic_mV=%.2f gateway_local_only=%s",
                    (unsigned long)s_ciclo_sen0193, (unsigned)channel,
                    samples.mux_change_discarded ? "yes" : "no",
                    raw_counts, (unsigned)samples.sample_count,
                    (unsigned)samples.requested_count, median_mv,
                    samples.minimum_millivolts,
                    samples.maximum_millivolts,
                    voc_mv,
                    (unsigned)s_sen0193_seco_mv_por_canal[channel],
                    (unsigned)s_sen0193_mojado_mv_por_canal[channel],
                    seco_efectivo_mv, mojado_efectivo_mv,
                    (unsigned long)modelo.pulldown_ohms,
                    connection_hint,
                    sen0193_nombre_estado(electrical_state),
                    sen0193_nombre_estado(persist->estable),
                    sen0193_nombre_estado(candidate),
                    (unsigned)persist->ciclos_pendientes,
                    (unsigned)CONFIG_TECLA_NODE_SEN0193_STATE_PERSISTENCE_CYCLES,
                    s_pull_down_47k_por_canal[channel] ? "configured" : "not_configured",
                    reason, report_reason, (unsigned)telemetry_health, median_mv,
                    diagnostic_sent ? "yes" : "no_capacity");
            }
        } else {
            s_estado_canales_ads[canales_ads1115[indice]] =
                (sen0193_estado_canal_t){0};
            ESP_LOGI(ETIQUETA,
                "cycle=%lu channel=A%u state=DISABLED reason=canal deshabilitado por configuracion del nodo",
                (unsigned long)s_ciclo_sen0193,
                (unsigned)canales_ads1115[indice]);
        }
    }
#endif

    return ESP_OK;
}
