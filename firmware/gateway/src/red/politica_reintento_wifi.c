#include "politica_reintento_wifi.h"

uint32_t tecla_gateway_wifi_retry_delay_ms(uint8_t failed_attempts)
{
    uint32_t delay_ms = TECLA_GATEWAY_WIFI_RETRY_INITIAL_MS;
    if (delay_ms > TECLA_GATEWAY_WIFI_RETRY_MAX_MS)
        delay_ms = TECLA_GATEWAY_WIFI_RETRY_MAX_MS;
    for (uint8_t attempt = 0U;
         attempt < failed_attempts && delay_ms < TECLA_GATEWAY_WIFI_RETRY_MAX_MS;
         ++attempt) {
        delay_ms *= 2U;
        if (delay_ms > TECLA_GATEWAY_WIFI_RETRY_MAX_MS)
            delay_ms = TECLA_GATEWAY_WIFI_RETRY_MAX_MS;
    }
    return delay_ms;
}
