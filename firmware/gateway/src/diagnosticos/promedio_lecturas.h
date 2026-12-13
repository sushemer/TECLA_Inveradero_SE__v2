#ifndef TECLA_GATEWAY_READING_AVERAGE_H
#define TECLA_GATEWAY_READING_AVERAGE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "tecla_wire_v3.h"

#ifdef ESP_PLATFORM
#include "sdkconfig.h"
#endif

#ifndef CONFIG_TECLA_GATEWAY_AVERAGE_WINDOW_SAMPLES
#define CONFIG_TECLA_GATEWAY_AVERAGE_WINDOW_SAMPLES 5
#endif
#ifndef CONFIG_TECLA_GATEWAY_AVERAGE_TRIM_MIN_SAMPLES
#define CONFIG_TECLA_GATEWAY_AVERAGE_TRIM_MIN_SAMPLES 3
#endif
#ifndef CONFIG_TECLA_GATEWAY_AVERAGE_RETENTION_CADENCES
#define CONFIG_TECLA_GATEWAY_AVERAGE_RETENTION_CADENCES 5
#endif

#if CONFIG_TECLA_GATEWAY_AVERAGE_WINDOW_SAMPLES < 3 || \
    CONFIG_TECLA_GATEWAY_AVERAGE_WINDOW_SAMPLES > 5
#error "La ventana del promedio debe conservar entre 3 y 5 muestras"
#endif
#if CONFIG_TECLA_GATEWAY_AVERAGE_TRIM_MIN_SAMPLES < 3 || \
    CONFIG_TECLA_GATEWAY_AVERAGE_TRIM_MIN_SAMPLES > \
        CONFIG_TECLA_GATEWAY_AVERAGE_WINDOW_SAMPLES
#error "El mínimo para recortar extremos debe estar entre 3 y el tamaño de ventana"
#endif
#if CONFIG_TECLA_GATEWAY_AVERAGE_RETENTION_CADENCES < 1 || \
    CONFIG_TECLA_GATEWAY_AVERAGE_RETENTION_CADENCES > 24
#error "La caducidad del promedio debe estar entre 1 y 24 cadencias"
#endif

#define TECLA_GATEWAY_AVERAGE_TARGET_SAMPLES \
    CONFIG_TECLA_GATEWAY_AVERAGE_WINDOW_SAMPLES
#define TECLA_GATEWAY_AVERAGE_TRIM_MIN_SAMPLES \
    CONFIG_TECLA_GATEWAY_AVERAGE_TRIM_MIN_SAMPLES
#define TECLA_GATEWAY_AVERAGE_RETENTION_INTERVALS \
    CONFIG_TECLA_GATEWAY_AVERAGE_RETENTION_CADENCES
#define TECLA_GATEWAY_AVERAGE_DEFAULT_SAMPLE_INTERVAL_SECONDS 600U
#define TECLA_GATEWAY_AVERAGE_MAX_SERIES 256U
#define TECLA_GATEWAY_AVERAGE_MAX_PER_SERIES TECLA_GATEWAY_AVERAGE_TARGET_SAMPLES
#define TECLA_GATEWAY_AVERAGE_SAMPLE_CAPACITY (TECLA_GATEWAY_AVERAGE_MAX_SERIES * TECLA_GATEWAY_AVERAGE_MAX_PER_SERIES)
#define TECLA_GATEWAY_AVERAGE_FRAME_DEDUPE_CAPACITY 512U

typedef struct {
    uint32_t firmware_node_id;
    uint8_t slot_code;
    uint8_t measurement_code;
    uint8_t manifest_revision[32];
    uint8_t assignment_revision[32];
    uint8_t sample_count;
    uint8_t sample_count_used;
    uint8_t sample_count_excluded;
    uint32_t retention_seconds;
    bool ready; // Hay al menos una muestra válida.
    bool target_reached; // Se llenó la ventana configurada.
    float average;
    double sum_accumulator; // Estado interno; no se serializa.
    float minimum_value; // Estado interno; no se serializa.
    float maximum_value; // Estado interno; no se serializa.
    uint64_t window_start_monotonic_us;
    uint64_t window_end_monotonic_us;
} tecla_gateway_reading_average_t;

typedef struct {
    uint32_t firmware_node_id;
    uint8_t slot_code;
    uint8_t measurement_code;
    uint8_t manifest_revision[32];
    uint8_t assignment_revision[32];
    bool used;
} tecla_gateway_average_series_key_t;

typedef struct {
    uint32_t firmware_node_id;
    uint8_t boot_id[16];
    uint32_t seq;
    uint64_t captured_monotonic_us;
    uint64_t retention_us;
    uint64_t frame_fingerprint;
    bool valid;
} tecla_gateway_average_frame_id_t;

typedef struct {
    uint16_t series_index;
    uint64_t captured_monotonic_us;
    uint64_t retention_us;
    float value;
    bool valid;
} tecla_gateway_average_sample_t;

typedef enum {
    TECLA_AVERAGE_OK = 0,
    TECLA_AVERAGE_DUPLICATE,
    TECLA_AVERAGE_SEQUENCE_CONFLICT,
    TECLA_AVERAGE_NO_ELIGIBLE_READINGS,
    TECLA_AVERAGE_INVALID_ARGUMENT,
    TECLA_AVERAGE_INVALID_FRAME,
    TECLA_AVERAGE_BUFFER_TOO_SMALL
} tecla_gateway_average_status_t;

typedef struct {
    tecla_gateway_average_series_key_t series[TECLA_GATEWAY_AVERAGE_MAX_SERIES];
    tecla_gateway_average_sample_t samples[TECLA_GATEWAY_AVERAGE_SAMPLE_CAPACITY];
    tecla_gateway_average_frame_id_t seen_frames[TECLA_GATEWAY_AVERAGE_FRAME_DEDUPE_CAPACITY];
    uint32_t duplicate_frames;
    uint32_t conflicting_frames;
    uint32_t dedupe_evictions;
    uint32_t dropped_series;
    uint32_t evicted_samples;
    uint16_t sample_count;
    uint16_t next_frame_slot;
} tecla_gateway_reading_average_cache_t;

typedef bool (*tecla_gateway_average_sensor_filter_fn)(void *context,
    uint32_t firmware_node_id, uint8_t slot_code, uint8_t measurement_code);

// Solo RAM. Al reiniciar el gateway se pierden muestras y deduplicación.
void tecla_gateway_reading_average_init(tecla_gateway_reading_average_cache_t *cache);

// Acepta telemetría del formato actual solo de nodo OPERATIVO y sensores FUNCIONANDO.
// Usa el reloj monotónico de recepción del gateway; no inventa una hora UTC.
// Excluye RSSI, estados administrativos y valores no finitos.
tecla_gateway_average_status_t tecla_gateway_reading_average_record_frame(
    tecla_gateway_reading_average_cache_t *cache,
    const uint8_t *frame,
    size_t frame_len,
    uint64_t gateway_received_monotonic_us);

// Filtro opcional de manifiesto/capacidades. Deduplica el frame original antes del filtro.
tecla_gateway_average_status_t tecla_gateway_reading_average_record_frame_filtered(
    tecla_gateway_reading_average_cache_t *cache,
    const uint8_t *frame,
    size_t frame_len,
    uint64_t gateway_received_monotonic_us,
    tecla_gateway_average_sensor_filter_fn sensor_filter,
    void *filter_context);

// Caduca muestras y calcula una media por nodo/ranura/medición y hashes de asignación.
// Toda ventana no vacía muestra media parcial; target_reached indica que se llenó.
tecla_gateway_average_status_t tecla_gateway_reading_average_snapshot(
    tecla_gateway_reading_average_cache_t *cache,
    uint64_t now_monotonic_us,
    tecla_gateway_reading_average_t *out,
    uint16_t out_capacity,
    uint16_t *count_out);

#endif
