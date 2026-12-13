#pragma once

#ifndef TECLA_GATEWAY_API_BASE_URL
#define TECLA_GATEWAY_API_BASE_URL CONFIG_TECLA_GATEWAY_API_BASE_URL
#endif

// Copie este archivo como gateway_config.local.h para configurar secretos.
// El archivo local está excluido de Git; no agregue claves a esta plantilla.
#define TECLA_GATEWAY_WIFI_SSID ""
#define TECLA_GATEWAY_WIFI_PASSWORD ""
#ifndef TECLA_GATEWAY_LOCAL_AP_SSID
#ifdef CONFIG_TECLA_GATEWAY_LOCAL_AP_SSID
#define TECLA_GATEWAY_LOCAL_AP_SSID CONFIG_TECLA_GATEWAY_LOCAL_AP_SSID
#else
#define TECLA_GATEWAY_LOCAL_AP_SSID "TECLA SSID"
#endif
#endif
#ifndef TECLA_GATEWAY_LOCAL_AP_MAX_CONNECTIONS
#ifdef CONFIG_TECLA_GATEWAY_LOCAL_AP_MAX_CONNECTIONS
#define TECLA_GATEWAY_LOCAL_AP_MAX_CONNECTIONS CONFIG_TECLA_GATEWAY_LOCAL_AP_MAX_CONNECTIONS
#else
#define TECLA_GATEWAY_LOCAL_AP_MAX_CONNECTIONS 4U
#endif
#endif
// Defina la clave privada del punto de acceso en gateway_config.local.h.
#define TECLA_GATEWAY_LOCAL_AP_PASSWORD "CONTRA"
// El canal de respaldo y el ID del gateway se configuran en menuconfig.
#ifndef TECLA_GATEWAY_SQL_ID
#ifdef CONFIG_TECLA_GATEWAY_SQL_ID
#define TECLA_GATEWAY_SQL_ID CONFIG_TECLA_GATEWAY_SQL_ID
#else
#define TECLA_GATEWAY_SQL_ID 0U
#endif
#endif
// Pegue la clave de la plataforma solo en gateway_config.local.h.
// No la guarde en sdkconfig ni en archivos versionados.
#define TECLA_GATEWAY_API_KEY ""
#define TECLA_GATEWAY_NODE2_MAC {0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U}
#define TECLA_GATEWAY_NODE4_MAC {0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U}
// Lista opcional de vínculos para pruebas sin servidor. Vacía por defecto.
// Use el ID técnico del nodo y su MAC STA; no son datos de autenticación.
#define TECLA_GATEWAY_V3_BINDING_COUNT 0U
#define TECLA_GATEWAY_V3_BINDINGS_INITIALIZER \
    { {0U, {0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U}} }
// Identificadores de medición usados por el servidor local de pruebas.
#define TECLA_API_TIPO_CO2 1U
#define TECLA_API_TIPO_LUZ 2U
#define TECLA_API_TIPO_HUMEDAD_SUELO 3U
#define TECLA_API_TIPO_TEMPERATURA 4U
#define TECLA_API_TIPO_HUMEDAD 5U
#define TECLA_API_TIPO_VPD 6U
