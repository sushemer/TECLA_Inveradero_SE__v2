#include <assert.h>
#include <stddef.h>
#include <stdio.h>

#include "retry_policy.h"

int main(void)
{
    assert(tecla_node_retry_sleep_seconds(30U, 1U, 3U, 10U) == 3U);
    assert(tecla_node_retry_sleep_seconds(30U, 2U, 3U, 10U) == 6U);
    assert(tecla_node_retry_sleep_seconds(30U, 3U, 3U, 10U) == 12U);
    assert(tecla_node_retry_sleep_seconds(30U, 4U, 3U, 10U) == 0U);

    assert(tecla_node_retry_sleep_seconds(600U, 1U, 3U, 10U) == 60U);
    assert(tecla_node_retry_sleep_seconds(600U, 2U, 3U, 10U) == 120U);
    assert(tecla_node_retry_sleep_seconds(600U, 3U, 3U, 10U) == 240U);
    assert(tecla_node_retry_sleep_seconds(1200U, 1U, 3U, 10U) == 120U);
    assert(tecla_node_retry_sleep_seconds(2400U, 1U, 3U, 10U) == 240U);
    assert(tecla_node_retry_sleep_seconds(3600U, 1U, 3U, 10U) == 360U);
    assert(tecla_node_retry_sleep_seconds(600U, 1U, 3U, 25U) == 150U);
    assert(tecla_node_retry_sleep_seconds(60U, 1U, 3U, 50U) == 30U);
    assert(tecla_node_retry_sleep_seconds(60U, 3U, 3U, 50U) == 60U);
    assert(tecla_node_retry_sleep_seconds(600U, 0U, 3U, 10U) == 0U);
    assert(tecla_node_retry_sleep_seconds(600U, 1U, 0U, 10U) == 0U);
    assert(tecla_node_retry_sleep_seconds(600U, 1U, 3U, 0U) == 0U);
    assert(tecla_node_retry_sleep_seconds(600U, 1U, 3U, 101U) == 0U);
    assert(tecla_node_retry_sleep_seconds(0U, 1U, 3U, 10U) == 0U);

    assert(tecla_node_sleep_jitter_seconds(0U, 10U) == 0U);
    assert(tecla_node_sleep_jitter_seconds(10U, 10U) == 10U);
    assert(tecla_node_sleep_jitter_seconds(11U, 10U) == 0U);
    assert(tecla_node_sleep_jitter_seconds(UINT32_MAX, UINT32_MAX) == UINT32_MAX);
    bool jitter_bucket_seen[11] = {false};
    for (uint32_t word = 0U; word < 1100U; ++word) {
        const uint32_t jitter = tecla_node_sleep_jitter_seconds(word, 10U);
        assert(jitter <= 10U);
        jitter_bucket_seen[jitter] = true;
    }
    for (size_t i = 0U; i < 11U; ++i) assert(jitter_bucket_seen[i]);

    puts("PASS: retry backoff scales with the normal interval and wake jitter is bounded");
    return 0;
}
