# Firmware de prueba de nodos 2 y 4

Perfiles del proyecto (desde esta carpeta):

```powershell
idf.py -B build-nodo2 set-target esp32c3 build
idf.py -B build-nodo4 -D "SDKCONFIG=sdkconfig.node4" -D "IDF_TARGET=esp32" -D "TECLA_NODO_ID=4" build
```

El Nodo 2 usa ESP32-C3, DHT22 y VEML7700. El Nodo 4 usa ESP32-WROOM, cuatro SEN0193 y ADS1115. El perfil 4 solo declara los SEN0193; el lector activo aún no tiene driver ADS1115 y no informa humedad de suelo.

`TECLA_SENSOR_PROFILE` selecciona las capacidades del binario; no es el ID SQL,
la MAC ni la identidad técnica. `firmware_node_id` se provisiona por consola
física y se guarda aparte en NVS. Mantenga un solo árbol de fuentes: cada nodo se
prepara con el perfil de sensores que realmente tiene instalado, sin crear una
copia completa del proyecto por combinación.

## Preparación de radio

Copie `src/configuracion/node_config.example.h` a `src/configuracion/node_config.local.h` y ponga la MAC STA del gateway en `TECLA_GATEWAY_STA_MAC`. El canal debe coincidir entre gateway y nodos. No compile para flashear hasta poner la MAC real del gateway.

El nodo anuncia capacidades/heartbeat cuando despierta; no puede recibir una
consulta del gateway mientras duerme. El gateway consulta el manifiesto de la API,
envía `MANIFEST_CONFIG` si los hashes no coinciden, y espera la confirmación y un
heartbeat actualizado antes de pedir medición. La configuración aplicada se
guarda en un blob NVS versionado con CRC. Sin manifiesto válido o con una ranura
que no corresponda al perfil compilado, el nodo no mide ni reporta como si esa
configuración estuviera aplicada.

Gateway y nodo consultan su MAC STA con `esp_wifi_get_mac(WIFI_IF_STA, ...)` y la imprimen por UART cuando la ruta v3 inicia correctamente. Para el nodo esto ocurre después de iniciar radio v3. Registre las MAC reales al provisionar las asignaciones; no use direcciones inventadas ni trate la MAC como autenticación criptográfica.

La opción `CONFIG_TECLA_NODE_WIRE_V3_RADIO` incluye recepción de `COMMAND_CONFIG`: el nodo valida modo, intervalos, slots y hashes contra el manifiesto aplicado, persiste el estado de la orden y responde `APPLIED` solo después de guardar la configuración/revisión. Tras reiniciar, una orden pendiente espera un despacho nuevo autorizado por el servidor; el nodo no tiene reloj UTC para evaluar vencimiento por sí mismo. El gateway ya incluye el consumidor HTTP status/lease/dispatch, FIFO NVS, envío por radio y reporte de ACK en código v3. Ambos caminos son optativos, desactivados por defecto y aún no se validan en ESP-IDF/hardware de extremo a extremo. Pruebas host del estado: `src/configuracion/command_config_state.*`, `src/storage/command_config_nvs.*` y `tests/command_config_state_test.c`.

El lector activo aún no lee el ADS1115. Si se integra más adelante, los voltajes se reportarán inicialmente en mV sin calibrar, nunca como porcentaje de humedad sin driver y calibración. Esta compilación no valida físicamente los sensores ni el alcance de radio.

Con `CONFIG_TECLA_NODE_WIRE_V3_RADIO` y `CONFIG_TECLA_NODE_TIMER_DEEP_SLEEP` habilitados, el ciclo programa el siguiente despertar y entra en sueño profundo temporizado. La frecuencia de batería 10/20/40/60 min no se aplica porque no existe lectura porcentual calibrada; se usa porcentaje como no disponible. La MAC/canal del gateway sigue en configuración local del nodo; no hay selección dinámica segura ni CCMP configurado. Sin v3, el firmware hace una lectura local y retorna sin radio ni sueño de ciclo.
