#ifndef TECLA_NODE_RETRY_POLICY_H
#define TECLA_NODE_RETRY_POLICY_H

#include <stdbool.h>
#include <stdint.h>

// Usa 10/20/40 % del intervalo normal; devuelve cero al agotarse los reintentos.
uint32_t tecla_node_retry_sleep_seconds(
    uint32_t normal_interval_seconds,
    uint8_t failure_streak,
    uint8_t max_quick_retry_wakes,
    uint8_t first_retry_percent);

// Selecciona una variación pequeña y acotada para separar los despertares.
uint32_t tecla_node_sleep_jitter_seconds(uint32_t random_word,
                                         uint32_t max_jitter_seconds);

#endif
