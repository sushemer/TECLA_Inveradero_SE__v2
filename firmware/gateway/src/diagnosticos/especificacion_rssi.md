# Especificación: RSSI ESP-NOW en diagnóstico local

## Alcance y término

Interpreto “SRS” del requisito como **RSSI** (*Received Signal Strength Indicator*). El valor se obtiene en el gateway al recibir una trama ESP-NOW; no es una medición calculada o transmitida por el nodo. Se expresa en dBm y sirve para diagnóstico orientativo del enlace recibido.

La implementación queda limitada a firmware y página local del gateway. RSSI no se agrega a manifiesto, heartbeat, telemetría central, comandos ni otro JSON enviado al servidor; tampoco se guarda muestra por muestra en NVS. La instrumentación no cambia estados administrativos, salud del sensor, decisiones de control ni automatizaciones.

## Estado actual y límites de esta etapa

- El callback activo está en `firmware/gateway/src/aplicacion/inicio_gateway.c` como `recibir_telemetria(const esp_now_recv_info_t *info, ...)`. Ahora copia RSSI y tiempo monotónico junto con la telemetría validada a la cola existente; el agregado ocurre en `procesar_cola`, fuera del callback.
- ESP-IDF invoca el callback de recepción desde la tarea Wi-Fi y recomienda que sea corto; los datos del descriptor son de uso en el callback. Por tanto, MAC, ID, RSSI y tiempo monotónico se deben copiar antes de retornar, y el cálculo de ventana/renderizado debe ocurrir en una tarea de menor prioridad.
- `firmware/gateway/src/red/servidor_web/servidor_local.c` sirve `/` y `/api/nodes` desde un SoftAP WPA2. El gateway permite que STA busque el router en cualquier canal permitido, y tras conectar sigue el canal reportado por este para ESP-NOW. El SoftAP local comparte la radio y también puede cambiar de canal; el teléfono puede necesitar reconectarse. Si STA no conecta en 60 s, el gateway conserva el canal local de respaldo y reintenta a 60 s, 2 min, 4 min y luego cada 5 min. Los nodos nuevos prueban su canal guardado y después recorren el rango regional de canales permitidos, guardando solo un canal confirmado por respuesta correlacionada.
- El formato de radio heredado usa una lista estática de nodos/MAC (IDs 2/4). El formato actual valida la vinculación explícita firmware_node_id↔MAC contra el manifiesto/configuración del gateway antes de aceptar el frame. En ambos casos una trama desconocida no se asigna por su RSSI.

La página local y los endpoints `/` y `/api/nodes` existen ahora. El seguimiento dinámico del canal y la búsqueda del nodo aún requieren build ESP-IDF y prueba en hardware. La radio puede perder temporalmente paquetes cuando el router cambia de canal; los nodos recuperan la comunicación en el siguiente ciclo de gestión si el gateway responde dentro de la ventana.

## Flujo de datos implementado

1. El callback valida punteros y metadatos de recepción y encola el frame; el worker valida formato y asociación MAC→ID. El formato heredado usa la lista estática (nodos 2/4), mientras que el formato actual usa el dispatcher y los vínculos explícitos del manifiesto.
2. Copia MAC, ID, `rx_ctrl->rssi` y tiempo monotónico a la cola de telemetría existente; no conserva punteros del callback.
3. El worker actualiza el monitor RAM protegido por mutex. La ventana por nodo es de 16 muestras; no se escribe a NVS.
4. `/api/nodes` sirve snapshot local y la página `/` muestra RSSI último/promedio/mín/máx/cantidad/edad. La cadencia esperada se toma del último reporte y su modo (lectura si operativo, gestión si mantenimiento/inactivo); sin reporte usa la cadencia de gestión del manifiesto, y sin manifiesto/reporte usa 600 s como valor provisional. El RSSI vence después del intervalo esperado más una tolerancia `max(30 s, 20%)`; la página indica el tiempo esperado, el tiempo restante y la edad. Sin muestra, indica que aún no se recibió señal; esto no marca al nodo como desconectado.
5. La cola RSSI todavía no es independiente: si se llena la cola de telemetría también se pierde esa observación RSSI. El callback no bloquea ni procesa el agregado.
6. Reiniciar pierde la ventana; no se persisten muestras ni agregados.

> **No usar RSSI como estado de nodo.** Es una observación puntual del receptor gateway, dependiente de una trama reciente; no prueba que el sensor esté sano ni garantiza que un comando llegue. La ausencia de RSSI reciente tampoco cambia por sí sola el estado del nodo.

## Superficie local implementada

`GET /api/nodes` y `/` sirven campos exclusivos de diagnóstico local. El endpoint implementado devuelve este shape (sin MAC porque el registry actual expone solo IDs 2/4):

```json
{"nodes":[{
  "firmware_node_id": 2,
  "rssi": {
    "has_sample": true,
    "last_dbm": -67,
    "age_ms": 840,
    "expected_interval_seconds": 600,
    "expected_interval_kind": "LECTURA",
    "next_expected_in_seconds": 599,
    "stale_after_seconds": 720,
    "stale": false,
    "count": 12,
    "min_dbm": -78,
    "average_dbm": -69.5,
    "max_dbm": -61
  }
}]}
```

La página local muestra “RSSI recibido por gateway (dBm)” y la edad. Este JSON es solo local y no se reutiliza como body central. El serializador central `enviar_backend()` construye su body desde los campos de telemetría permitidos y excluye el monitor RSSI.

## Archivos implementados

| Archivo | Trabajo implementado |
|---|---|
| `firmware/gateway/src/aplicacion/inicio_gateway.c` | Captura metadata de recepción y usa un mutex breve para compartir agregado con el servidor. El callback solo copia/enfila; `enviar_backend()` no lee RSSI. |
| `firmware/gateway/src/diagnosticos/monitor_rssi.h` y `.c` | Ventana RAM por firmware_node_id, last/min/promedio/máx y edad. |
| `firmware/gateway/src/red/servidor_web/servidor_local.h` y `.c` | Página `/` y endpoint local `/api/nodes`, fuera del callback ESP-NOW. |
| `firmware/gateway/src/configuracion/configuracion_gateway.ejemplo.h` | SSID y clave de ejemplo WPA2 para AP local; reemplazar la clave antes de uso. |
| `firmware/gateway/src/CMakeLists.txt` | Compila los módulos y declara `esp_http_server`/`esp_timer`. |
| `Pruebas/Pasarela/Diagnosticos/` | Pruebas host del agregado RSSI; el guard del serializador está en `Pruebas/Pasarela/Telemetria/`. |

La integración usa los archivos activos listados arriba. No modifica API, backend o web central ni la variante alternativa de laptop.

## Pruebas ejecutadas y evidencia pendiente

1. PASS host GCC: agregado `[-80,-60,-70]`, aislamiento, edad/obsolescencia y ventana llena; la política prueba cadencias de 1, 10 y 60 minutos con tolerancia dinámica.
2. PASS source guard: callback copia RSSI/tiempo a cola y no agrega; serializer central no referencia RSSI.
3. PASS de sintaxis `servidor_local.c` con headers host stub, `pagina_local.c` y los dos scripts JavaScript extraídos de la página; no valida HTTP ni la configuración real de ESP-IDF.
4. Pendiente: ejecución HTTP con snapshots, AP sin STA, convivencia de canal y clientes AP en board real.
5. Pendiente: build con ESP-IDF 5.5.2 en build nuevo externo y evidencia física separada.

## Dependencia y evidencia

ESP-IDF 5.5 define `esp_now_recv_info_t.rx_ctrl` como metadata Rx de la trama y documenta que el callback de recepción corre en la tarea Wi-Fi; recomienda copiar datos necesarios a una cola y procesarlos en una tarea de menor prioridad. La guía Wi-Fi identifica RSSI como potencia recibida en dBm. Ver [ESP-NOW, ESP-IDF 5.5](https://docs.espressif.com/projects/esp-idf/en/v5.5/esp32/api-reference/network/esp_now.html) y [Wi-Fi, ESP-IDF 5.5](https://docs.espressif.com/projects/esp-idf/en/v5.5/esp32/api-reference/network/esp_wifi.html). Build IDF/hardware pendientes; ahí debe verificarse el header exacto y el comportamiento AP+STA/canal.

## Estado de esta entrega

**Vertical slice implementada en código; build ESP-IDF y hardware pendientes.** El callback copia RSSI (`info->rx_ctrl->rssi`) y tiempo monotónico; el worker agrega en RAM (8 nodos, 16 muestras). La página `/` y `/api/nodes` muestran último, mínimo, promedio, máximo, cantidad, edad y vencimiento relativo a la cadencia informada. El panel también presenta el inventario validado del manifiesto, promedios ambientales y lecturas individuales de sensores en mantenimiento; estos últimos permanecen en caché RAM local (16, TTL 5 h), no se envían a API ni se guardan en NVS. El JSON central no incorpora RSSI. El gateway sigue el canal del router al conectar; al perder conexión mantiene el AP local en el canal de respaldo y reintenta. Los nodos prueban el canal confirmado y buscan en el rango regional configurado. No hay `IDF_PATH`/`idf.py` accesible; no se compiló ESP-IDF, no se probó físicamente ni se flasheó.
