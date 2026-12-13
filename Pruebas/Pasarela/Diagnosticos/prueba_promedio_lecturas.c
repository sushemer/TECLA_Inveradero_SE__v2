#include "../../../firmware/gateway/src/diagnosticos/promedio_lecturas.h"

#include <assert.h>
#include <float.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static size_t make_frame_with_interval(uint8_t *out, uint32_t node_id, uint8_t boot_seed,
                         uint32_t seq, uint8_t mode, uint8_t sensor_health,
                         uint8_t slot, uint8_t measurement, float value,
                         uint8_t revision_seed, uint16_t sample_interval_seconds)
{
    tecla_wire_v3_header_t header = {0};
    header.firmware_node_id = node_id;
    header.type = TECLA_WIRE_V3_TELEMETRY;
    header.seq = seq;
    for (size_t i = 0U; i < sizeof(header.boot_id); ++i)
        header.boot_id[i] = (uint8_t)(boot_seed + i);
    header.boot_id[6] = (uint8_t)((header.boot_id[6] & 0x0fU) | 0x40U);
    header.boot_id[8] = (uint8_t)((header.boot_id[8] & 0x3fU) | 0x80U);

    tecla_wire_v3_message_t message = {0};
    message.telemetry.effective_mode = mode;
    message.telemetry.sample_interval_s = sample_interval_seconds;
    message.telemetry.sample_uptime_ms = (uint64_t)seq * sample_interval_seconds * 1000U;
    message.telemetry.time_quality = 0U;
    message.telemetry.battery_percent = UINT8_MAX;
    message.telemetry.reading_count = 1U;
    memset(message.telemetry.manifest_revision, revision_seed, 32U);
    memset(message.telemetry.assignment_revision, (uint8_t)(revision_seed + 1U), 32U);
    message.telemetry.readings[0] = (tecla_wire_v3_reading_t){
        .slot_code = slot,
        .measurement_code = measurement,
        .sensor_health = sensor_health,
        .value = value,
    };

    size_t length = 0U;
    assert(tecla_wire_v3_encode_typed(&header, &message, out,
        TECLA_WIRE_V3_MAX_FRAME_SIZE, &length) == TECLA_WIRE_V3_OK);
    return length;
}

static size_t make_frame(uint8_t *out, uint32_t node_id, uint8_t boot_seed,
                         uint32_t seq, uint8_t mode, uint8_t sensor_health,
                         uint8_t slot, uint8_t measurement, float value,
                         uint8_t revision_seed)
{
    return make_frame_with_interval(out, node_id, boot_seed, seq, mode,
        sensor_health, slot, measurement, value, revision_seed, 600U);
}

static uint16_t snapshot(tecla_gateway_reading_average_cache_t *cache,
                         uint64_t now_us,
                         tecla_gateway_reading_average_t *out,
                         uint16_t capacity)
{
    uint16_t count = 0U;
    assert(tecla_gateway_reading_average_snapshot(cache, now_us, out,
        capacity, &count) == TECLA_AVERAGE_OK);
    return count;
}

static bool allow_only_veml_slot(void *context, uint32_t firmware_node_id,
                                 uint8_t slot_code, uint8_t measurement_code)
{
    (void)context;
    return firmware_node_id == 42U && slot_code == 2U && measurement_code == 7U;
}

static void test_five_unique_samples_and_raw_frame_preserved(void)
{
    tecla_gateway_reading_average_cache_t cache;
    tecla_gateway_reading_average_init(&cache);
    const uint64_t minute = UINT64_C(60000000);
    uint8_t frames[5][TECLA_WIRE_V3_MAX_FRAME_SIZE];
    const float values[] = {20.0f, 22.0f, 24.0f, 26.0f, 28.0f};
    for (uint32_t i = 0U; i < 5U; ++i) {
        const size_t length = make_frame(frames[i], 42U, 7U, i + 1U,
            1U, 1U, 1U, 1U, values[i], 3U);
        uint8_t before[TECLA_WIRE_V3_MAX_FRAME_SIZE];
        memcpy(before, frames[i], length);
        assert(tecla_gateway_reading_average_record_frame(&cache, frames[i],
            length, (uint64_t)(i + 1U) * minute) == TECLA_AVERAGE_OK);
        assert(memcmp(before, frames[i], length) == 0);
    }

    tecla_gateway_reading_average_t averages[4];
    assert(snapshot(&cache, 5U * minute, averages, 4U) == 1U);
    assert(averages[0].ready && averages[0].target_reached &&
           averages[0].sample_count == 5U);
    assert(fabsf(averages[0].average - 24.0f) < 0.001f);
    assert(averages[0].firmware_node_id == 42U && averages[0].slot_code == 1U);
    assert(averages[0].measurement_code == 1U);
    assert(averages[0].window_start_monotonic_us == minute);
    assert(averages[0].window_end_monotonic_us == 5U * minute);
}

static void test_partial_mean_is_available_before_five_samples(void)
{
    tecla_gateway_reading_average_cache_t cache;
    tecla_gateway_reading_average_init(&cache);
    uint8_t frame[TECLA_WIRE_V3_MAX_FRAME_SIZE];
    const float values[] = {10.0f, 20.0f, 30.0f, 40.0f, 50.0f};
    const uint64_t hour = UINT64_C(3600000000);
    float sum = 0.0f;
    float min_value = values[0];
    float max_value = values[0];

    for (uint32_t i = 0U; i < 5U; ++i) {
        const size_t length = make_frame_with_interval(frame, 42U, 8U, i + 1U,
            1U, 1U, 1U, 1U, values[i], 3U, 3600U);
        sum += values[i];
        if (values[i] < min_value) min_value = values[i];
        if (values[i] > max_value) max_value = values[i];
        assert(tecla_gateway_reading_average_record_frame(&cache, frame,
            length, (uint64_t)(i + 1U) * hour) == TECLA_AVERAGE_OK);

        tecla_gateway_reading_average_t averages[1];
        assert(snapshot(&cache, (uint64_t)(i + 1U) * hour, averages, 1U) == 1U);
        assert(averages[0].sample_count == i + 1U);
        assert(averages[0].sample_count_used == (i + 1U >= 3U ? i - 1U : i + 1U));
        assert(averages[0].sample_count_excluded == (i + 1U >= 3U ? 2U : 0U));
        assert(averages[0].ready);
        assert(averages[0].target_reached == (i == 4U));
        const float expected_average = i + 1U < 3U
            ? sum / (float)(i + 1U)
            : (sum - min_value - max_value) / (float)(i - 1U);
        assert(fabsf(averages[0].average - expected_average) < 0.001f);
    }
}

static void test_each_sample_expires_after_its_reported_cadence(void)
{
    tecla_gateway_reading_average_cache_t cache;
    tecla_gateway_reading_average_init(&cache);
    uint8_t frame[TECLA_WIRE_V3_MAX_FRAME_SIZE];
    tecla_gateway_reading_average_t averages[2];
    const uint64_t minute = UINT64_C(60000000);

    size_t length = make_frame_with_interval(frame, 42U, 31U, 1U, 1U, 1U,
        1U, 1U, 10.0f, 3U, 600U);
    assert(tecla_gateway_reading_average_record_frame(&cache, frame, length, minute) ==
           TECLA_AVERAGE_OK);
    length = make_frame_with_interval(frame, 42U, 32U, 1U, 1U, 1U,
        1U, 1U, 20.0f, 3U, 3600U);
    assert(tecla_gateway_reading_average_record_frame(&cache, frame, length, 2U * minute) ==
           TECLA_AVERAGE_OK);

    // A los 50 minutos vence la muestra de 10 min; la muestra por hora sigue vigente.
    assert(snapshot(&cache, 51U * minute, averages, 2U) == 1U);
    assert(averages[0].sample_count == 1U && averages[0].average == 20.0f &&
           averages[0].retention_seconds == 18000U);
    // La muestra por hora vence al completar su propio límite de cinco intervalos.
    assert(snapshot(&cache, 302U * minute, averages, 2U) == 0U);
}

static void test_trimmed_mean_removes_one_low_and_high_when_possible(void)
{
    tecla_gateway_reading_average_cache_t cache;
    tecla_gateway_reading_average_init(&cache);
    uint8_t frame[TECLA_WIRE_V3_MAX_FRAME_SIZE];
    const float values[] = {1.0f, 2.0f, 3.0f, 4.0f, 1000.0f};
    for (uint32_t i = 0U; i < 5U; ++i) {
        const size_t length = make_frame(frame, 42U, 30U, i + 1U,
            1U, 1U, 1U, 1U, values[i], 3U);
        assert(tecla_gateway_reading_average_record_frame(&cache, frame,
            length, (uint64_t)(i + 1U) * UINT64_C(1000000)) == TECLA_AVERAGE_OK);
        tecla_gateway_reading_average_t average[1];
        assert(snapshot(&cache, (uint64_t)(i + 1U) * UINT64_C(1000000),
            average, 1U) == 1U);
        if (i == 0U) assert(average[0].average == 1.0f);
        if (i == 1U) assert(fabsf(average[0].average - 1.5f) < 0.001f);
    }
    tecla_gateway_reading_average_t average[1];
    assert(snapshot(&cache, UINT64_C(5000000), average, 1U) == 1U);
    assert(average[0].sample_count == 5U && average[0].sample_count_used == 3U &&
           average[0].sample_count_excluded == 2U && average[0].average == 3.0f);
}

static void test_duplicate_retry_and_conflicting_sequence(void)
{
    tecla_gateway_reading_average_cache_t cache;
    tecla_gateway_reading_average_init(&cache);
    uint8_t frame[TECLA_WIRE_V3_MAX_FRAME_SIZE];
    const size_t length = make_frame(frame, 42U, 9U, 17U, 1U, 1U, 1U, 1U,
                                     25.0f, 3U);
    assert(tecla_gateway_reading_average_record_frame(&cache, frame, length,
        100U) == TECLA_AVERAGE_OK);
    assert(tecla_gateway_reading_average_record_frame(&cache, frame, length,
        200U) == TECLA_AVERAGE_DUPLICATE);

    uint8_t conflict[TECLA_WIRE_V3_MAX_FRAME_SIZE];
    const size_t conflict_len = make_frame(conflict, 42U, 9U, 17U, 1U, 1U,
        1U, 1U, 26.0f, 3U);
    assert(tecla_gateway_reading_average_record_frame(&cache, conflict,
        conflict_len, 300U) == TECLA_AVERAGE_SEQUENCE_CONFLICT);
    assert(cache.duplicate_frames == 1U && cache.conflicting_frames == 1U);

    tecla_gateway_reading_average_t averages[2];
    assert(snapshot(&cache, 300U, averages, 2U) == 1U);
    assert(averages[0].sample_count == 1U && averages[0].ready &&
           !averages[0].target_reached && averages[0].average == 25.0f);
}

static void test_manifest_filter_excludes_unassigned_sensor_without_mutating_frame(void)
{
    tecla_gateway_reading_average_cache_t cache;
    tecla_gateway_reading_average_init(&cache);
    uint8_t frame[TECLA_WIRE_V3_MAX_FRAME_SIZE];
    size_t length = make_frame(frame, 42U, 19U, 1U, 1U, 1U,
        1U, 1U, 21.5f, 3U);
    uint8_t original[TECLA_WIRE_V3_MAX_FRAME_SIZE];
    memcpy(original, frame, length);
    assert(tecla_gateway_reading_average_record_frame_filtered(&cache, frame,
        length, 100U, allow_only_veml_slot, NULL) ==
        TECLA_AVERAGE_NO_ELIGIBLE_READINGS);
    assert(memcmp(original, frame, length) == 0);

    length = make_frame(frame, 42U, 19U, 2U, 1U, 1U,
        2U, 7U, 130.0f, 3U);
    memcpy(original, frame, length);
    assert(tecla_gateway_reading_average_record_frame_filtered(&cache, frame,
        length, 200U, allow_only_veml_slot, NULL) == TECLA_AVERAGE_OK);
    assert(memcmp(original, frame, length) == 0);
    tecla_gateway_reading_average_t averages[2];
    assert(snapshot(&cache, 200U, averages, 2U) == 1U);
    assert(averages[0].slot_code == 2U && averages[0].measurement_code == 7U &&
           averages[0].sample_count == 1U && averages[0].ready &&
           !averages[0].target_reached && averages[0].average == 130.0f);
}

static void test_mean_intermediates_do_not_overflow_for_finite_float_samples(void)
{
    tecla_gateway_reading_average_cache_t cache;
    tecla_gateway_reading_average_init(&cache);
    uint8_t frame[TECLA_WIRE_V3_MAX_FRAME_SIZE];
    for (uint32_t seq = 1U; seq <= 5U; ++seq) {
        const size_t length = make_frame(frame, 42U, 10U, seq, 1U, 1U,
            1U, 1U, FLT_MAX, 3U);
        assert(tecla_gateway_reading_average_record_frame(&cache, frame,
            length, (uint64_t)seq) == TECLA_AVERAGE_OK);
    }
    tecla_gateway_reading_average_t averages[1];
    assert(snapshot(&cache, 5U, averages, 1U) == 1U);
    assert(averages[0].ready && averages[0].target_reached &&
           averages[0].sample_count == 5U);
    assert(isfinite(averages[0].average) && averages[0].average == FLT_MAX);
}

static void test_underfilled_expiry_and_restart(void)
{
    tecla_gateway_reading_average_cache_t cache;
    tecla_gateway_reading_average_init(&cache);
    uint8_t frame[TECLA_WIRE_V3_MAX_FRAME_SIZE];
    const size_t length = make_frame(frame, 42U, 11U, 1U, 1U, 1U, 1U,
                                     2U, 50.0f, 4U);
    assert(tecla_gateway_reading_average_record_frame(&cache, frame, length,
        1U) == TECLA_AVERAGE_OK);
    tecla_gateway_reading_average_t averages[2];
    assert(snapshot(&cache, 1U, averages, 2U) == 1U);
    assert(averages[0].sample_count == 1U && averages[0].ready &&
           !averages[0].target_reached && averages[0].average == 50.0f);
    assert(snapshot(&cache, 1U + UINT64_C(3000000000),
                    averages, 2U) == 0U);

    // La caché del gateway no es persistente: init representa un reinicio.
    assert(tecla_gateway_reading_average_record_frame(&cache, frame, length,
        2U) == TECLA_AVERAGE_OK);
    tecla_gateway_reading_average_init(&cache);
    assert(snapshot(&cache, 3U, averages, 2U) == 0U);
}

static void test_invalid_health_and_nonoperative_node_are_excluded(void)
{
    tecla_gateway_reading_average_cache_t cache;
    tecla_gateway_reading_average_init(&cache);
    uint8_t frame[TECLA_WIRE_V3_MAX_FRAME_SIZE];
    size_t length = make_frame(frame, 42U, 12U, 1U, 1U, 3U, 1U, 1U,
                               20.0f, 3U);
    assert(tecla_gateway_reading_average_record_frame(&cache, frame, length,
        10U) == TECLA_AVERAGE_NO_ELIGIBLE_READINGS);
    length = make_frame(frame, 42U, 12U, 2U, 2U, 1U, 1U, 1U,
                        21.0f, 3U);
    assert(tecla_gateway_reading_average_record_frame(&cache, frame, length,
        20U) == TECLA_AVERAGE_NO_ELIGIBLE_READINGS);
    tecla_gateway_reading_average_t averages[2];
    assert(snapshot(&cache, 20U, averages, 2U) == 0U);

    length = make_frame(frame, 42U, 12U, 3U, 1U, 1U, 1U, 6U,
                        22.0f, 3U);
    assert(tecla_gateway_reading_average_record_frame(&cache, frame, length,
        30U) == TECLA_AVERAGE_NO_ELIGIBLE_READINGS);
    assert(snapshot(&cache, 30U, averages, 2U) == 0U);

    length = make_frame(frame, 42U, 12U, 4U, 1U, 1U, 1U, 1U, 22.0f, 3U);
    const float nan_value = NAN;
    memcpy(frame + TECLA_WIRE_V3_HEADER_SIZE + 83U + 3U,
           &nan_value, sizeof(nan_value));
    assert(tecla_gateway_reading_average_record_frame(&cache, frame, length,
        40U) == TECLA_AVERAGE_INVALID_FRAME);
    assert(snapshot(&cache, 40U, averages, 2U) == 0U);
}

static void test_series_separation_and_latest_five(void)
{
    tecla_gateway_reading_average_cache_t cache;
    tecla_gateway_reading_average_init(&cache);
    uint8_t frame[TECLA_WIRE_V3_MAX_FRAME_SIZE];
    const uint64_t minute = UINT64_C(60000000);
    for (uint32_t i = 1U; i <= 17U; ++i) {
        const size_t length = make_frame(frame, 42U, 13U, i, 1U, 1U, 1U, 1U,
            (float)i, 3U);
        assert(tecla_gateway_reading_average_record_frame(&cache, frame,
            length, (uint64_t)i * minute) == TECLA_AVERAGE_OK);
    }
    // Un hash de mapeo nuevo separa muestras aunque coincidan sensor y medición.
    const size_t changed_len = make_frame(frame, 42U, 13U, 18U, 1U, 1U,
        1U, 1U, 100.0f, 9U);
    assert(tecla_gateway_reading_average_record_frame(&cache, frame,
        changed_len, 18U * minute) == TECLA_AVERAGE_OK);

    tecla_gateway_reading_average_t averages[4];
    assert(snapshot(&cache, 18U * minute, averages, 4U) == 2U);
    bool found_old_mapping = false;
    bool found_new_mapping = false;
    for (uint16_t i = 0U; i < 2U; ++i) {
        if (averages[i].manifest_revision[0] == 3U) {
            found_old_mapping = true;
            assert(averages[i].sample_count == 5U && averages[i].ready &&
                   averages[i].target_reached);
            assert(fabsf(averages[i].average - 15.0f) < 0.001f);
        } else if (averages[i].manifest_revision[0] == 9U) {
            found_new_mapping = true;
            assert(averages[i].sample_count == 1U && averages[i].ready &&
                   !averages[i].target_reached && averages[i].average == 100.0f);
        }
    }
    assert(found_old_mapping && found_new_mapping);
    assert(cache.evicted_samples == 12U);
}

static void test_ten_nodes_and_two_hundred_forty_series_capacity(void)
{
    tecla_gateway_reading_average_cache_t cache;
    tecla_gateway_reading_average_init(&cache);
    uint8_t frame[TECLA_WIRE_V3_MAX_FRAME_SIZE];
    uint32_t sequences[10] = {0};
    for (uint8_t sample = 1U; sample <= 5U; ++sample) {
        for (uint32_t node = 1U; node <= 10U; ++node) {
            for (uint8_t slot = 1U; slot <= 8U; ++slot) {
                const uint8_t metrics[] = {1U, 2U, 7U};
                for (size_t metric_index = 0U; metric_index < 3U; ++metric_index) {
                    const size_t length = make_frame(frame, node,
                        (uint8_t)(20U + node), ++sequences[node - 1U], 1U,
                        1U, slot, metrics[metric_index],
                        (float)sample + (float)metric_index, 3U);
                    assert(tecla_gateway_reading_average_record_frame(&cache,
                        frame, length, (uint64_t)sample * UINT64_C(60000000)) ==
                        TECLA_AVERAGE_OK);
                }
            }
        }
    }
    tecla_gateway_reading_average_t averages[TECLA_GATEWAY_AVERAGE_MAX_SERIES];
    assert(snapshot(&cache, UINT64_C(300000000), averages,
                    TECLA_GATEWAY_AVERAGE_MAX_SERIES) == 240U);
    assert(cache.sample_count == 1200U && cache.evicted_samples == 0U);
    for (uint16_t i = 0U; i < 240U; ++i)
        assert(averages[i].ready && averages[i].target_reached &&
               averages[i].sample_count == 5U);
}

static void test_latest_five_eviction_for_all_supported_series(void)
{
    tecla_gateway_reading_average_cache_t cache;
    tecla_gateway_reading_average_init(&cache);
    uint8_t frame[TECLA_WIRE_V3_MAX_FRAME_SIZE];
    uint32_t sequences[10] = {0};
    uint64_t now_us = 0U;
    for (uint8_t sample = 0U; sample < TECLA_GATEWAY_AVERAGE_MAX_PER_SERIES + 2U; ++sample) {
        for (uint32_t node = 1U; node <= 10U; ++node) {
            for (uint8_t slot = 1U; slot <= 8U; ++slot) {
                const uint8_t metrics[] = {1U, 2U, 7U};
                for (size_t metric_index = 0U; metric_index < 3U; ++metric_index) {
                    const size_t length = make_frame(frame, node,
                        (uint8_t)(40U + node), ++sequences[node - 1U], 1U,
                        1U, slot, metrics[metric_index], (float)sample, 3U);
                    now_us += UINT64_C(1000000);
                    assert(tecla_gateway_reading_average_record_frame(&cache,
                        frame, length, now_us) == TECLA_AVERAGE_OK);
                }
            }
        }
    }
    assert(cache.sample_count == 1200U);
    assert(cache.sample_count <= TECLA_GATEWAY_AVERAGE_SAMPLE_CAPACITY);
    assert(cache.evicted_samples == 2U * 240U); // Dos expulsiones en cada una de 240 series.
    tecla_gateway_reading_average_t averages[TECLA_GATEWAY_AVERAGE_MAX_SERIES];
    assert(snapshot(&cache, now_us, averages, TECLA_GATEWAY_AVERAGE_MAX_SERIES) == 240U);
    for (uint16_t i = 0U; i < 240U; ++i) {
        assert(averages[i].ready && averages[i].target_reached &&
               averages[i].sample_count == 5U);
        assert(fabsf(averages[i].average - 4.0f) < 0.001f);
    }
}

static void test_sen0193_soil_percent_is_averaged_as_environmental_data(void)
{
    tecla_gateway_reading_average_cache_t cache;
    tecla_gateway_reading_average_init(&cache);
    uint8_t frame[TECLA_WIRE_V3_MAX_FRAME_SIZE];
    const float values[] = {5.0f, 50.0f, 95.0f};
    for (uint32_t i = 0U; i < 3U; ++i) {
        const size_t length = make_frame(frame, 42U, 51U, i + 1U,
            1U, 1U, TECLA_WIRE_V3_SLOT_SEN0193_A0,
            TECLA_WIRE_V3_MEASUREMENT_SOIL_MOISTURE_PERCENT, values[i], 3U);
        assert(tecla_gateway_reading_average_record_frame(&cache, frame,
            length, (uint64_t)(i + 1U) * UINT64_C(1000000)) == TECLA_AVERAGE_OK);
    }
    tecla_gateway_reading_average_t averages[1];
    assert(snapshot(&cache, UINT64_C(3000000), averages, 1U) == 1U);
    assert(averages[0].slot_code == TECLA_WIRE_V3_SLOT_SEN0193_A0);
    assert(averages[0].measurement_code ==
        TECLA_WIRE_V3_MEASUREMENT_SOIL_MOISTURE_PERCENT);
    assert(averages[0].sample_count == 3U && averages[0].sample_count_used == 1U);
    assert(fabsf(averages[0].average - 50.0f) < 0.001f);
}

int main(void)
{
    test_five_unique_samples_and_raw_frame_preserved();
    tecla_gateway_reading_average_cache_t diagnostic_cache;
    tecla_gateway_reading_average_init(&diagnostic_cache);
    uint8_t diagnostic_frame[TECLA_WIRE_V3_MAX_FRAME_SIZE];
    const size_t diagnostic_length = make_frame(diagnostic_frame, 42U, 29U,
        1U, 1U, 1U, 0x10U,
        TECLA_WIRE_V3_MEASUREMENT_DIAGNOSTIC_MILLIVOLTS, 2300.0f, 3U);
    assert(tecla_gateway_reading_average_record_frame(&diagnostic_cache,
        diagnostic_frame, diagnostic_length, UINT64_C(1000000)) ==
        TECLA_AVERAGE_NO_ELIGIBLE_READINGS);
    tecla_gateway_reading_average_t diagnostic_averages[4];
    assert(snapshot(&diagnostic_cache, UINT64_C(1000000),
        diagnostic_averages, 4U) == 0U);
    test_sen0193_soil_percent_is_averaged_as_environmental_data();
    test_partial_mean_is_available_before_five_samples();
    test_each_sample_expires_after_its_reported_cadence();
    test_trimmed_mean_removes_one_low_and_high_when_possible();
    test_duplicate_retry_and_conflicting_sequence();
    test_manifest_filter_excludes_unassigned_sensor_without_mutating_frame();
    test_mean_intermediates_do_not_overflow_for_finite_float_samples();
    test_underfilled_expiry_and_restart();
    test_invalid_health_and_nonoperative_node_are_excluded();
    test_series_separation_and_latest_five();
    test_ten_nodes_and_two_hundred_forty_series_capacity();
    test_latest_five_eviction_for_all_supported_series();
    puts("PASS gateway_reading_average_partial_window_dedupe_expiry_invalid_restart_raw");
    return 0;
}
