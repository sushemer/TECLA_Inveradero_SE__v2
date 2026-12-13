#include <assert.h>
#include <stdint.h>

#include "politica_reintento_wifi.h"

int main(void)
{
    assert(tecla_gateway_wifi_retry_delay_ms(0U) == 60000U);
    assert(tecla_gateway_wifi_retry_delay_ms(1U) == 120000U);
    assert(tecla_gateway_wifi_retry_delay_ms(2U) == 240000U);
    assert(tecla_gateway_wifi_retry_delay_ms(3U) == 300000U);
    assert(tecla_gateway_wifi_retry_delay_ms(4U) == 300000U);
    assert(tecla_gateway_wifi_retry_delay_ms(UINT8_MAX) == 300000U);
    return 0;
}
