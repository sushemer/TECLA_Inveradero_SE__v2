#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"

esp_err_t prueba_espnow_iniciar(uint8_t canal, bool permitir_transmision);
void prueba_espnow_detener(void);
esp_err_t prueba_espnow_transmitir(void);
uint32_t prueba_espnow_paquetes_recibidos(void);
