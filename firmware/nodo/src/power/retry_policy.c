#include "retry_policy.h"

uint32_t tecla_node_retry_sleep_seconds(
    uint32_t normal_interval_seconds,
    uint8_t failure_streak,
    uint8_t max_quick_retry_wakes,
    uint8_t first_retry_percent)
{
    if (failure_streak == 0U || failure_streak > max_quick_retry_wakes ||
        max_quick_retry_wakes == 0U || normal_interval_seconds == 0U ||
        first_retry_percent == 0U || first_retry_percent > 100U) return 0U;

    uint64_t delay_seconds =
        ((uint64_t)normal_interval_seconds * first_retry_percent + 99U) / 100U;
    if (delay_seconds == 0U) delay_seconds = 1U;
    const uint8_t exponent = (uint8_t)(failure_streak - 1U);
    for (uint8_t i = 0U; i < exponent && delay_seconds < normal_interval_seconds; ++i)
        delay_seconds *= 2U;
    if (delay_seconds > normal_interval_seconds)
        delay_seconds = normal_interval_seconds;
    return (uint32_t)delay_seconds;
}

uint32_t tecla_node_sleep_jitter_seconds(uint32_t random_word,
                                         uint32_t max_jitter_seconds)
{
    if (max_jitter_seconds == 0U) return 0U;
    if (max_jitter_seconds == UINT32_MAX) return random_word;
    return random_word % (max_jitter_seconds + 1U);
}
