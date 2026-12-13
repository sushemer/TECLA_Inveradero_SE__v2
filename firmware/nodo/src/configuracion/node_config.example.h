#pragma once

// Este archivo solo conserva compatibilidad con la variante de escritorio.
// El firmware activo obtiene la MAC y el canal desde menuconfig y NVS.
#define TECLA_ESPNOW_CHANNEL 1U // Canal inicial si NVS aún no tiene uno confirmado.
#define TECLA_GATEWAY_STA_MAC {0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U}
#ifndef CONFIG_TECLA_NODE_ACK_TIMEOUT_MS
#define CONFIG_TECLA_NODE_ACK_TIMEOUT_MS 2000U
#endif
#ifndef TECLA_ACK_TIMEOUT_MS
#define TECLA_ACK_TIMEOUT_MS CONFIG_TECLA_NODE_ACK_TIMEOUT_MS
#endif
