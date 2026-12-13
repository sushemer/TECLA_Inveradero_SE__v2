#ifndef TECLA_GATEWAY_STATUS_LED_H
#define TECLA_GATEWAY_STATUS_LED_H

#include "esp_err.h"

typedef enum {
    TECLA_GATEWAY_LED_BOOTING = 0,
    TECLA_GATEWAY_LED_WIFI_CONNECTING,
    TECLA_GATEWAY_LED_WIFI_OFFLINE,
    TECLA_GATEWAY_LED_LOCAL_ONLY,
    TECLA_GATEWAY_LED_API_WAITING,
    TECLA_GATEWAY_LED_API_READY,
    TECLA_GATEWAY_LED_API_REJECTED,
    TECLA_GATEWAY_LED_API_UNAVAILABLE
} tecla_gateway_status_led_state_t;

typedef enum {
    TECLA_GATEWAY_LED_ACTIVITY_NODE_FRAME = 0,
    TECLA_GATEWAY_LED_ACTIVITY_HTTP_REQUEST
} tecla_gateway_status_led_activity_t;

// El fallo del indicador no debe impedir que el gateway continúe funcionando.
esp_err_t tecla_gateway_status_led_init(void);
void tecla_gateway_status_led_set_state(tecla_gateway_status_led_state_t state);
void tecla_gateway_status_led_show_activity(
    tecla_gateway_status_led_activity_t activity);

#endif
