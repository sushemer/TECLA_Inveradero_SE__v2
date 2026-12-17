#ifndef TECLA_GATEWAY_AP_SETTINGS_H
#define TECLA_GATEWAY_AP_SETTINGS_H

#include <stdbool.h>
#include <stddef.h>

#include "esp_err.h"

#define TECLA_GATEWAY_AP_SSID_CAPACITY 33U
#define TECLA_GATEWAY_AP_PASSWORD_CAPACITY 64U

// SSID y contraseña del punto de acceso local del gateway (WPA2).
typedef struct {
    char ssid[TECLA_GATEWAY_AP_SSID_CAPACITY];
    char password[TECLA_GATEWAY_AP_PASSWORD_CAPACITY];
} tecla_gateway_ap_settings_t;

// SSID de 1 a 32 caracteres; contraseña WPA2 de 8 a 63 caracteres imprimibles.
bool tecla_gateway_ap_settings_valid(const tecla_gateway_ap_settings_t *settings);

// Carga lo guardado en NVS; si no hay nada válido deja los valores por defecto.
esp_err_t tecla_gateway_ap_settings_load(tecla_gateway_ap_settings_t *settings,
    const char *default_ssid, const char *default_password, bool *custom_out);

esp_err_t tecla_gateway_ap_settings_save(const tecla_gateway_ap_settings_t *settings);

// Borra lo guardado; al reiniciar vuelven el SSID y la contraseña por defecto.
esp_err_t tecla_gateway_ap_settings_erase(void);

#endif
