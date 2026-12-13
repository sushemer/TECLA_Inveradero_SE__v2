#pragma once

#include <stdint.h>

#if defined(ESP_PLATFORM)
#include "sdkconfig.h"
#endif

#ifndef TECLA_GATEWAY_WIFI_RETRY_INITIAL_MS
#if defined(CONFIG_TECLA_GATEWAY_WIFI_RETRY_BASE_MS)
#define TECLA_GATEWAY_WIFI_RETRY_INITIAL_MS CONFIG_TECLA_GATEWAY_WIFI_RETRY_BASE_MS
#else
#define TECLA_GATEWAY_WIFI_RETRY_INITIAL_MS 60000U
#endif
#endif

#ifndef TECLA_GATEWAY_WIFI_RETRY_MAX_MS
#if defined(CONFIG_TECLA_GATEWAY_WIFI_RETRY_MAX_MS)
#define TECLA_GATEWAY_WIFI_RETRY_MAX_MS CONFIG_TECLA_GATEWAY_WIFI_RETRY_MAX_MS
#else
#define TECLA_GATEWAY_WIFI_RETRY_MAX_MS 300000U
#endif
#endif

// Retorna la espera escalonada, limitada por el máximo configurado.
uint32_t tecla_gateway_wifi_retry_delay_ms(uint8_t failed_attempts);
