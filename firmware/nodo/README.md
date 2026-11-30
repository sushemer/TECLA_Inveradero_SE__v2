# Firmware de prueba de nodos 2 y 4

Perfiles del proyecto (desde esta carpeta):

```powershell
idf.py -B build-nodo2 set-target esp32c3 build
idf.py -B build-nodo4 -D "SDKCONFIG=sdkconfig.node4" -D "IDF_TARGET=esp32" -D "TECLA_NODO_ID=4" build
```

El Nodo 2 usa ESP32-C3, DHT22 y VEML7700. El Nodo 4 usa ESP32-WROOM, cuatro SEN0193 y ADS1115. El perfil 4 solo declara los SEN0193; el lector activo aún no tiene driver ADS1115 y no informa humedad de suelo.

## Preparación de radio

Copie `src/configuracion/node_config.example.h` a `src/configuracion/node_config.local.h` y ponga la MAC STA del gateway en `TECLA_GATEWAY_STA_MAC`. El canal debe coincidir entre gateway y nodos. No compile para flashear hasta poner la MAC real del gateway.

El gateway activo consulta su MAC STA con `esp_wifi_get_mac(WIFI_IF_STA, ...)` y la imprime por UART. El nodo activo aún no consulta ni imprime su propia MAC STA; obténgala por una herramienta de provisioning/diagnóstico autorizada antes de cargar la allowlist. No use direcciones inventadas ni trate la MAC como autenticación criptográfica.

El lector activo aún no lee el ADS1115. Si se integra más adelante, los voltajes se reportarán inicialmente en mV sin calibrar, nunca como porcentaje de humedad sin driver y calibración. Esta compilación no valida físicamente los sensores ni el alcance de radio.
