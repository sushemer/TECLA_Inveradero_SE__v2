#include "promedio_lecturas.h"

#include <math.h>
#include <string.h>

#define MODE_OPERATIVE 1U
#define SENSOR_HEALTH_FUNCTIONING 1U

static bool bytes_nonzero(const uint8_t *bytes, size_t length)
{
    uint8_t any = 0U;
    for (size_t i = 0U; i < length; ++i) any |= bytes[i];
    return any != 0U;
}

static uint64_t fingerprint(const uint8_t *bytes, size_t length)
{
    uint64_t hash = UINT64_C(14695981039346656037);
    for (size_t i = 0U; i < length; ++i) {
        hash ^= bytes[i];
        hash *= UINT64_C(1099511628211);
    }
    return hash;
}

static uint64_t retention_us_for_interval(uint16_t sample_interval_seconds)
{
    const uint64_t retention_seconds =
        (uint64_t)sample_interval_seconds * TECLA_GATEWAY_AVERAGE_RETENTION_INTERVALS;
    return retention_seconds * UINT64_C(1000000);
}

static bool expired(uint64_t captured_us, uint64_t now_us, uint64_t retention_us)
{
    return now_us < captured_us ||
           retention_us == 0U || now_us - captured_us >= retention_us;
}

static bool environmental_measurement(uint8_t code)
{
    // Solo series ambientales. Excluye mV de diagnóstico del SEN0193.
    return code == TECLA_WIRE_V3_MEASUREMENT_TEMPERATURE_C ||
           code == TECLA_WIRE_V3_MEASUREMENT_RELATIVE_HUMIDITY_PERCENT ||
           code == TECLA_WIRE_V3_MEASUREMENT_SOIL_MOISTURE_PERCENT ||
           code == TECLA_WIRE_V3_MEASUREMENT_ILLUMINANCE_LUX;
}

static void prune(tecla_gateway_reading_average_cache_t *cache, uint64_t now_us)
{
    for (size_t i = 0U; i < TECLA_GATEWAY_AVERAGE_SAMPLE_CAPACITY; ++i) {
        if (cache->samples[i].valid && expired(cache->samples[i].captured_monotonic_us,
                now_us, cache->samples[i].retention_us)) {
            cache->samples[i].valid = false;
            cache->sample_count--;
        }
    }
    for (size_t i = 0U; i < TECLA_GATEWAY_AVERAGE_FRAME_DEDUPE_CAPACITY; ++i) {
        if (cache->seen_frames[i].valid &&
            expired(cache->seen_frames[i].captured_monotonic_us, now_us,
                    cache->seen_frames[i].retention_us)) {
            cache->seen_frames[i].valid = false;
        }
    }
}

static bool same_frame(const tecla_gateway_average_frame_id_t *seen,
                       const tecla_wire_v3_header_t *header)
{
    return seen->valid && seen->firmware_node_id == header->firmware_node_id &&
           seen->seq == header->seq &&
           memcmp(seen->boot_id, header->boot_id, sizeof(seen->boot_id)) == 0;
}

static bool same_series_key(const tecla_gateway_average_series_key_t *key,
                            uint32_t node_id, const uint8_t manifest[32],
                            const uint8_t assignment[32], uint8_t slot,
                            uint8_t measurement)
{
    return key->used && key->firmware_node_id == node_id &&
           key->slot_code == slot && key->measurement_code == measurement &&
           memcmp(key->manifest_revision, manifest, 32U) == 0 &&
           memcmp(key->assignment_revision, assignment, 32U) == 0;
}

static bool series_has_samples(const tecla_gateway_reading_average_cache_t *cache,
                               uint16_t series_index)
{
    for (size_t i = 0U; i < TECLA_GATEWAY_AVERAGE_SAMPLE_CAPACITY; ++i) {
        if (cache->samples[i].valid && cache->samples[i].series_index == series_index)
            return true;
    }
    return false;
}

static uint16_t find_or_create_series(tecla_gateway_reading_average_cache_t *cache,
                                      uint32_t node_id, const uint8_t manifest[32],
                                      const uint8_t assignment[32], uint8_t slot,
                                      uint8_t measurement)
{
    uint16_t free_index = TECLA_GATEWAY_AVERAGE_MAX_SERIES;
    for (uint16_t i = 0U; i < TECLA_GATEWAY_AVERAGE_MAX_SERIES; ++i) {
        tecla_gateway_average_series_key_t *key = &cache->series[i];
        if (same_series_key(key, node_id, manifest, assignment, slot, measurement))
            return i;
        if (free_index == TECLA_GATEWAY_AVERAGE_MAX_SERIES &&
            (!key->used || !series_has_samples(cache, i))) free_index = i;
    }
    if (free_index == TECLA_GATEWAY_AVERAGE_MAX_SERIES) return free_index;
    tecla_gateway_average_series_key_t *key = &cache->series[free_index];
    memset(key, 0, sizeof(*key));
    key->firmware_node_id = node_id;
    key->slot_code = slot;
    key->measurement_code = measurement;
    memcpy(key->manifest_revision, manifest, 32U);
    memcpy(key->assignment_revision, assignment, 32U);
    key->used = true;
    return free_index;
}

static size_t find_oldest_for_series(
    const tecla_gateway_reading_average_cache_t *cache, uint16_t series_index,
    uint8_t *series_count)
{
    size_t oldest_index = TECLA_GATEWAY_AVERAGE_SAMPLE_CAPACITY;
    uint64_t oldest_time = UINT64_MAX;
    *series_count = 0U;
    for (size_t i = 0U; i < TECLA_GATEWAY_AVERAGE_SAMPLE_CAPACITY; ++i) {
        const tecla_gateway_average_sample_t *sample = &cache->samples[i];
        if (!sample->valid || sample->series_index != series_index) continue;
        (*series_count)++;
        if (sample->captured_monotonic_us < oldest_time) {
            oldest_time = sample->captured_monotonic_us;
            oldest_index = i;
        }
    }
    return oldest_index;
}

static size_t find_free_sample(const tecla_gateway_reading_average_cache_t *cache)
{
    for (size_t i = 0U; i < TECLA_GATEWAY_AVERAGE_SAMPLE_CAPACITY; ++i) {
        if (!cache->samples[i].valid) return i;
    }
    return TECLA_GATEWAY_AVERAGE_SAMPLE_CAPACITY;
}

static size_t find_oldest_sample(const tecla_gateway_reading_average_cache_t *cache)
{
    size_t oldest_index = TECLA_GATEWAY_AVERAGE_SAMPLE_CAPACITY;
    uint64_t oldest_time = UINT64_MAX;
    for (size_t i = 0U; i < TECLA_GATEWAY_AVERAGE_SAMPLE_CAPACITY; ++i) {
        if (cache->samples[i].valid && cache->samples[i].captured_monotonic_us < oldest_time) {
            oldest_time = cache->samples[i].captured_monotonic_us;
            oldest_index = i;
        }
    }
    return oldest_index;
}

static bool store_reading(tecla_gateway_reading_average_cache_t *cache,
                          const tecla_wire_v3_header_t *header,
                          const tecla_wire_v3_telemetry_t *telemetry,
                          const tecla_wire_v3_reading_t *reading,
                          uint64_t received_us)
{
    const uint16_t series_index = find_or_create_series(cache,
        header->firmware_node_id, telemetry->manifest_revision,
        telemetry->assignment_revision, reading->slot_code,
        reading->measurement_code);
    if (series_index >= TECLA_GATEWAY_AVERAGE_MAX_SERIES) {
        cache->dropped_series++;
        return false;
    }
    uint8_t current_count = 0U;
    size_t index = find_oldest_for_series(cache, series_index, &current_count);
    if (current_count >= TECLA_GATEWAY_AVERAGE_MAX_PER_SERIES) {
        // Conserva solo las muestras más recientes del límite configurado.
        cache->samples[index].valid = false;
        cache->sample_count--;
        cache->evicted_samples++;
    }
    index = find_free_sample(cache);
    if (index == TECLA_GATEWAY_AVERAGE_SAMPLE_CAPACITY) {
        index = find_oldest_sample(cache);
        if (index == TECLA_GATEWAY_AVERAGE_SAMPLE_CAPACITY) return false;
        cache->samples[index].valid = false;
        cache->sample_count--;
        cache->evicted_samples++;
    }

    tecla_gateway_average_sample_t *sample = &cache->samples[index];
    memset(sample, 0, sizeof(*sample));
    sample->series_index = series_index;
    sample->captured_monotonic_us = received_us;
    sample->retention_us = retention_us_for_interval(telemetry->sample_interval_s);
    sample->value = reading->value;
    sample->valid = true;
    cache->sample_count++;
    return true;
}

void tecla_gateway_reading_average_init(tecla_gateway_reading_average_cache_t *cache)
{
    if (cache != NULL) memset(cache, 0, sizeof(*cache));
}

tecla_gateway_average_status_t tecla_gateway_reading_average_record_frame(
    tecla_gateway_reading_average_cache_t *cache, const uint8_t *frame,
    size_t frame_len, uint64_t gateway_received_monotonic_us)
{
    return tecla_gateway_reading_average_record_frame_filtered(cache, frame,
        frame_len, gateway_received_monotonic_us, NULL, NULL);
}

tecla_gateway_average_status_t tecla_gateway_reading_average_record_frame_filtered(
    tecla_gateway_reading_average_cache_t *cache, const uint8_t *frame,
    size_t frame_len, uint64_t gateway_received_monotonic_us,
    tecla_gateway_average_sensor_filter_fn sensor_filter, void *filter_context)
{
    if (cache == NULL || frame == NULL || frame_len == 0U)
        return TECLA_AVERAGE_INVALID_ARGUMENT;

    tecla_wire_v3_header_t header;
    tecla_wire_v3_message_t message;
    if (tecla_wire_v3_decode_typed(frame, frame_len, &header, &message) != TECLA_WIRE_V3_OK ||
        header.type != TECLA_WIRE_V3_TELEMETRY || header.firmware_node_id == 0U ||
        header.seq == 0U || header.seq == UINT32_MAX ||
        !bytes_nonzero(header.boot_id, sizeof(header.boot_id)) ||
        message.telemetry.sample_interval_s == 0U) {
        return TECLA_AVERAGE_INVALID_FRAME;
    }

    prune(cache, gateway_received_monotonic_us);
    const uint64_t digest = fingerprint(frame, frame_len);
    for (size_t i = 0U; i < TECLA_GATEWAY_AVERAGE_FRAME_DEDUPE_CAPACITY; ++i) {
        tecla_gateway_average_frame_id_t *seen = &cache->seen_frames[i];
        if (!same_frame(seen, &header)) continue;
        if (seen->frame_fingerprint == digest) {
            cache->duplicate_frames++;
            return TECLA_AVERAGE_DUPLICATE;
        }
        cache->conflicting_frames++;
        return TECLA_AVERAGE_SEQUENCE_CONFLICT;
    }

    const uint16_t frame_slot = cache->next_frame_slot;
    tecla_gateway_average_frame_id_t *seen = &cache->seen_frames[frame_slot];
    if (seen->valid) cache->dedupe_evictions++;
    memset(seen, 0, sizeof(*seen));
    seen->firmware_node_id = header.firmware_node_id;
    memcpy(seen->boot_id, header.boot_id, sizeof(seen->boot_id));
    seen->seq = header.seq;
    seen->captured_monotonic_us = gateway_received_monotonic_us;
    seen->retention_us = retention_us_for_interval(message.telemetry.sample_interval_s);
    seen->frame_fingerprint = digest;
    seen->valid = true;
    cache->next_frame_slot = (uint16_t)((frame_slot + 1U) % TECLA_GATEWAY_AVERAGE_FRAME_DEDUPE_CAPACITY);

    const tecla_wire_v3_telemetry_t *telemetry = &message.telemetry;
    if (telemetry->effective_mode != MODE_OPERATIVE) return TECLA_AVERAGE_NO_ELIGIBLE_READINGS;
    uint8_t accepted = 0U;
    for (uint8_t i = 0U; i < telemetry->reading_count; ++i) {
        const tecla_wire_v3_reading_t *reading = &telemetry->readings[i];
        if (reading->sensor_health != SENSOR_HEALTH_FUNCTIONING ||
            reading->slot_code == 0U || reading->slot_code == UINT8_MAX ||
            !environmental_measurement(reading->measurement_code) ||
            !isfinite(reading->value)) continue;
        if (sensor_filter != NULL && !sensor_filter(filter_context,
                header.firmware_node_id, reading->slot_code,
                reading->measurement_code)) continue;
        if (store_reading(cache, &header, telemetry, reading,
                          gateway_received_monotonic_us)) accepted++;
    }
    return accepted == 0U ? TECLA_AVERAGE_NO_ELIGIBLE_READINGS : TECLA_AVERAGE_OK;
}

tecla_gateway_average_status_t tecla_gateway_reading_average_snapshot(
    tecla_gateway_reading_average_cache_t *cache, uint64_t now_monotonic_us,
    tecla_gateway_reading_average_t *out, uint16_t out_capacity,
    uint16_t *count_out)
{
    if (cache == NULL || count_out == NULL || (out == NULL && out_capacity != 0U))
        return TECLA_AVERAGE_INVALID_ARGUMENT;
    prune(cache, now_monotonic_us);
    *count_out = 0U;
    for (size_t i = 0U; i < TECLA_GATEWAY_AVERAGE_SAMPLE_CAPACITY; ++i) {
        const tecla_gateway_average_sample_t *sample = &cache->samples[i];
        if (!sample->valid) continue;
        const tecla_gateway_average_series_key_t *key =
            &cache->series[sample->series_index];
        uint16_t result_index = 0U;
        while (result_index < *count_out &&
               !(out[result_index].firmware_node_id == key->firmware_node_id &&
                 out[result_index].slot_code == key->slot_code &&
                 out[result_index].measurement_code == key->measurement_code &&
                 memcmp(out[result_index].manifest_revision, key->manifest_revision, 32U) == 0 &&
                 memcmp(out[result_index].assignment_revision, key->assignment_revision, 32U) == 0))
            result_index++;
        if (result_index == *count_out) {
            if (*count_out >= out_capacity || *count_out >= TECLA_GATEWAY_AVERAGE_MAX_SERIES)
                return TECLA_AVERAGE_BUFFER_TOO_SMALL;
            tecla_gateway_reading_average_t *average = &out[*count_out];
            memset(average, 0, sizeof(*average));
            average->firmware_node_id = key->firmware_node_id;
            average->slot_code = key->slot_code;
            average->measurement_code = key->measurement_code;
            memcpy(average->manifest_revision, key->manifest_revision, 32U);
            memcpy(average->assignment_revision, key->assignment_revision, 32U);
            average->window_start_monotonic_us = sample->captured_monotonic_us;
            average->window_end_monotonic_us = sample->captured_monotonic_us;
            (*count_out)++;
        }
        tecla_gateway_reading_average_t *average = &out[result_index];
        // Usa double para evitar desbordar la suma de muestras float válidas.
        if (average->sample_count == 0U) {
            average->minimum_value = sample->value;
            average->maximum_value = sample->value;
        } else {
            if (sample->value < average->minimum_value)
                average->minimum_value = sample->value;
            if (sample->value > average->maximum_value)
                average->maximum_value = sample->value;
        }
        average->sample_count++;
        average->sum_accumulator += (double)sample->value;
        if (sample->captured_monotonic_us >= average->window_end_monotonic_us) {
            average->window_end_monotonic_us = sample->captured_monotonic_us;
            average->retention_seconds = (uint32_t)(sample->retention_us /
                                                     UINT64_C(1000000));
        }
        if (sample->captured_monotonic_us < average->window_start_monotonic_us)
            average->window_start_monotonic_us = sample->captured_monotonic_us;
        if (sample->captured_monotonic_us > average->window_end_monotonic_us)
            average->window_end_monotonic_us = sample->captured_monotonic_us;
    }
    for (uint16_t i = 0U; i < *count_out; ++i) {
        out[i].ready = out[i].sample_count > 0U;
        out[i].target_reached =
            out[i].sample_count >= TECLA_GATEWAY_AVERAGE_TARGET_SAMPLES;
        if (out[i].sample_count >= TECLA_GATEWAY_AVERAGE_TRIM_MIN_SAMPLES) {
            out[i].sample_count_excluded = 2U;
            out[i].sample_count_used = (uint8_t)(out[i].sample_count - 2U);
            out[i].average = (float)((out[i].sum_accumulator -
                (double)out[i].minimum_value - (double)out[i].maximum_value) /
                out[i].sample_count_used);
        } else {
            out[i].sample_count_used = out[i].sample_count;
            out[i].average = out[i].sample_count > 0U
                ? (float)(out[i].sum_accumulator / out[i].sample_count) : 0.0f;
        }
    }
    return TECLA_AVERAGE_OK;
}
