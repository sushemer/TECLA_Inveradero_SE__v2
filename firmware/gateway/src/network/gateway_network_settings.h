#ifndef TECLA_GATEWAY_NETWORK_SETTINGS_H
#define TECLA_GATEWAY_NETWORK_SETTINGS_H

#include <stdbool.h>
#include <stddef.h>

#include "esp_err.h"

#define TECLA_GATEWAY_WIFI_SSID_CAPACITY 33U
#define TECLA_GATEWAY_WIFI_PASSWORD_CAPACITY 64U
#define TECLA_GATEWAY_API_BASE_URL_CAPACITY 256U

typedef struct {
    char wifi_ssid[TECLA_GATEWAY_WIFI_SSID_CAPACITY];
    char wifi_password[TECLA_GATEWAY_WIFI_PASSWORD_CAPACITY];
    char api_base_url[TECLA_GATEWAY_API_BASE_URL_CAPACITY];
} tecla_gateway_network_settings_t;

void tecla_gateway_network_settings_defaults(
    tecla_gateway_network_settings_t *settings,
    const char *wifi_ssid,
    const char *wifi_password,
    const char *api_base_url);

bool tecla_gateway_network_settings_valid(
    const tecla_gateway_network_settings_t *settings);

esp_err_t tecla_gateway_network_settings_load(
    tecla_gateway_network_settings_t *settings,
    const tecla_gateway_network_settings_t *defaults,
    bool *loaded_from_nvs);

esp_err_t tecla_gateway_network_settings_save(
    const tecla_gateway_network_settings_t *settings);

#endif
