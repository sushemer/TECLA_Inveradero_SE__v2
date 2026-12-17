# Firmware de nodos y gateway

## Estructura

| Carpeta | Contenido |
|---|---|
| `firmware/nodo/` | Proyecto ESP-IDF del nodo. |
| `firmware/gateway/` | Proyecto ESP-IDF del gateway C5. |
| `firmware/protocol/v3/` | Formato de las tramas ESP-NOW actuales, compartido por ambos. "v3" es el formato del paquete, no la versión del producto. |
| `firmware/comun/operacion/` | Código compartido: cadencia por batería, ciclo del nodo, control de envío. |
| `firmware/comun/protocolo/` | Formato heredado (v2). El gateway aún lo acepta, pero no se usa en equipos nuevos. |
| `Pruebas/` | Prototipos históricos. No forman parte de ningún build. |

### Nodo (`firmware/nodo/src`)

| Carpeta | Función |
|---|---|
| `app/app_main.c` | Arranque y ciclo completo del nodo. |
| `sensors/` | Lectura y validación de DHT22, VEML7700 y ADS1115/SEN0193. |
| `radio/` | ESP-NOW: búsqueda de canal y conversación con el gateway. |
| `power/` | Batería (ADC), política de cadencia, reintentos y programación del despertar. |
| `storage/` | NVS: identidad (`tecla_identity` / `node_id_v1`, ID provisional por MAC) y configuración recibida. |
| `configuracion/` | Estado de la configuración aplicada (manifiesto y órdenes). |

### Gateway (`firmware/gateway/src`)

| Carpeta | Función |
|---|---|
| `aplicacion/inicio_gateway.c` | Arranque, Wi-Fi, cliente de la API, puente de telemetría. Es el archivo más grande. |
| `radio/` | Envío ESP-NOW serializado. |
| `registro/` | Copia válida del manifiesto en NVS. |
| `telemetria/` | Traduce lecturas del nodo al formato de la API. |
| `cola/`, `comandos/` | Cola de lecturas y cola durable de órdenes (8 en NVS). |
| `descubrimiento/` | Placas oídas que no están en el manifiesto. |
| `diagnosticos/` | Señal (RSSI), promedios y lecturas locales en RAM. |
| `red/wifi/`, `red/servidor_web/` | Conexión al router, punto de acceso propio y página local. |
| `configuracion/` | Encabezados de configuración. `gateway_config.local.h` es local y no se sube. |

## Compilar y grabar

Requiere ESP-IDF 5.5.2 (en la PC del proyecto: `C:\esp\v5.5.2\esp-idf\export.bat`). Use una carpeta de build y un `sdkconfig` por equipo para no mezclar configuraciones. El paso a paso completo está en [procedimientos.md](procedimientos.md); este es el resumen.

```powershell
# Nodo 4 (ESP32 clásico)
idf.py -B build-nodo4 -D SDKCONFIG=sdkconfig.node4 menuconfig
idf.py -B build-nodo4 -D SDKCONFIG=sdkconfig.node4 -p COMx flash monitor

# Gateway (set-target solo la primera vez)
idf.py -B build-c5 set-target esp32c5
idf.py -B build-c5 menuconfig
idf.py -B build-c5 build
idf.py -B build-c5 -p COMx flash monitor
```

Los nodos C3 usan `set-target esp32c3`. `set-target` rehace la configuración: no lo ejecute sobre un `sdkconfig.nodeN` que ya funciona. Hay valores de partida en `firmware/nodo/config/*.defaults` y `sdkconfig.nodeN`; revíselos contra el cableado real en vez de copiarlos a ciegas. Si una C3 no aparece por USB, vea la guía de recuperación por UART del proyecto.

## Configuración (menuconfig)

**Nodo** ("Configuración y comunicación del nodo TECLA"):

- `TECLA_NODE_ESPNOW_ENABLE`: conecta el nodo con el gateway. Viene apagado; sin él, el nodo solo mide localmente.
- `TECLA_NODE_GATEWAY_STA_MAC`: MAC Wi-Fi (STA) del gateway, la que imprime al arrancar.
- `TECLA_NODE_GATEWAY_WAKE_INITIAL_SECONDS`: cadencia mientras no reciba una del gateway (30 s por defecto).
- `TECLA_NODE_SENSOR_DHT22`, `_VEML7700`, `_SEN0193` y sus pines: cada sensor se activa por separado.
- `TECLA_NODE_ID_FROM_GATEWAY` (activo por defecto): la placa toma el ID que le asigna la web por su MAC.
- `TECLA_NODE_IDENTITY_CONSOLE`: consola serie para grabar el `firmware_node_id` a mano. Solo como alternativa; desactívela al instalar.

**Gateway** ("TECLA gateway"):

- `TECLA_GATEWAY_ESPNOW_NODES_ENABLE`: comunicación con nodos. Debe estar encendida igual que en los nodos.
- `TECLA_GATEWAY_SQL_ID` y `TECLA_GATEWAY_API_BASE_URL`: identidad y dirección de la API. La clave va en `gateway_config.local.h`, nunca en Git ni en la documentación.
- Wi-Fi y canales, punto de acceso local, LED, umbrales de batería y cadencias por nivel, ventana de promedios.
- Las opciones `TECLA_GATEWAY_TEST_*` son solo para pruebas de banco.

## Ciclo del nodo

1. Despierta por temporizador y carga su identidad y configuración desde NVS. Si no tiene ID, usa uno provisional tomado de su MAC hasta que el gateway le dé el definitivo.
2. Mide la batería y busca al gateway por ESP-NOW (rendezvous).
3. Si el gateway se lo pide, toma una muestra y la envía con el nivel de batería.
4. Guarda la cadencia recibida en NVS y vuelve a dormir (deep sleep).

La cadencia la calcula el gateway: parte del intervalo base de la ficha del nodo y, si el nodo es de batería y el intervalo es de 600 s o más, la alarga según el nivel de carga. Si la ficha dice corriente directa (`tipo_alimentacion = CORRIENTE_DIRECTA` en el manifiesto), usa el intervalo tal cual.

Mientras duerme no puede recibir nada: los cambios de configuración llegan en el siguiente despertar.

## Ciclo del gateway

1. Arranca, levanta su punto de acceso local y se conecta al router.
2. Descarga el manifiesto de la API, lo valida y lo guarda en NVS. Sin red, usa la última copia válida.
3. Atiende a cada nodo vinculado: le entrega cadencia, recibe lecturas, las traduce y las sube a la API.
4. Anuncia a la API las placas que oye y no están vinculadas.
5. Envía su heartbeat periódicamente y cada 15 s consulta órdenes pendientes.

La página local (Wi-Fi del gateway, `192.168.4.1`) muestra resumen, detalle por nodo, conexión y configuración (Wi-Fi, URL de la API, cadencias por batería). No crea vínculos: esos solo se hacen en la web.

## LED del gateway

Azul pulsando: arranque. Ámbar doble destello: conectando al router. Rojo doble destello: sin router (la página local sigue disponible). Ámbar pulsando: con router, esperando a la API. Verde fijo: la API respondió bien en los últimos 5 minutos. El LED rojo fijo de la placa es solo de alimentación.
