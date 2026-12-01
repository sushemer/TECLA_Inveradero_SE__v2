# Estructura del gateway

`src/CMakeLists.txt` registra el componente ESP-IDF. `app/app_main.c` coordina la ruta legacy v2 y una ruta v3 opcional para manifiesto, gestión de nodos, telemetría, órdenes y diagnósticos locales.

| Ruta | Función y estado |
|---|---|
| `app/app_main.c` | V2 mantiene el envío legacy. V3 valida ID+MAC, consulta manifiesto/órdenes, responde a nodos despiertos, administra FIFO raw volátil, telemetría HTTP, cola de comandos, RSSI, último reporte, medias y caché de mantenimiento. V3 está desactivado por defecto. |
| `registry/gateway_registry.c/.h` | Lista ID técnico + MAC, usada para allowlist. |
| `registry/gateway_manifest_cache.c/.h` | Snapshot compacto completo con revisiones, nodos, sensores, ranuras y tipos SQL. `gateway_manifest_cache_nvs.*` lo valida y guarda completo en NVS; no confundir con la lista antigua ID/MAC. |
| `queue/command_queue.c/.h` | FIFO durable de comandos en NVS; consumidor HTTP status/lease/dispatch, radio, ACK y reporte están conectados en código v3. Solo transmite con una autorización reciente. |
| `diagnostics/rssi_monitor.c/.h` | RSSI por trama en RAM, separado de datos ambientales. |
| `diagnostics/reading_average.c/.h` | Promedia en RAM las cinco muestras ambientales válidas más recientes por nodo/ranura/medición dentro de cinco horas. No guarda ni envía agregados. |
| `diagnostics/telemetry_cache.c/.h` | Hasta 16 lecturas individuales de sensores `EN MANTENIMIENTO` por cinco horas, solo local, RAM y pérdida tras reinicio. Se filtra usando el manifiesto exacto. |
| `network/web_server/local_server.c/.h` | Página local `/`, `/api/nodes`, `/api/averages`, `/api/local-readings` y configuración de red. Muestra inventario de manifiesto, capacidades declaradas, últimos reportes, gestión, RSSI, medias y lecturas diagnósticas locales. |
| `telemetry/telemetry_bridge.c/.h` | Verifica revisión, mapea ranura a sensor/tipo SQL del manifiesto y crea POST v3 de lecturas crudas. |
| `network/gateway_api_url.c/.h` | Construye URL central desde una base configurable localmente. |
| `network/gateway_network_settings.c/.h` | Guarda SSID/clave de router y URL base en NVS. La página no permite cambiar ID SQL ni clave individual del gateway. |

## Flujo y límites

Con `CONFIG_TECLA_GATEWAY_WIRE_V3_RADIO=y`, gateway consulta manifiesto cada 60 s cuando hay STA; el snapshot completo validado queda en NVS. El nodo despierta, anuncia capacidades/heartbeat, espera ventana de gestión y mide solo si recibe `SAMPLE_REQUEST`. No se contacta por radio a nodos dormidos. Los comandos pasan por status→lease→dispatch de servidor y FIFO durable local antes de radio; APPLIED/REJECTED requiere ACK de aplicación correlacionado. Una orden recibida por gateway o callback MAC no significa que el nodo la haya aplicado.

La página local muestra si el registro viene de API, última copia válida o respaldo. Un nodo sin reporte no se presenta como desconectado. El promedio exige cinco muestras válidas recientes y se pierde al reiniciar. El caché de mantenimiento es de hasta 16 lecturas y cinco horas, solo local; el caché no es almacenamiento permanente. La FIFO raw de telemetría central tiene 64 frames en RAM; al llenarse aplica NACK/backpressure y no preserva nuevas muestras para envío central. Los buffers de telemetría, RSSI, reportes, medias y mantenimiento no son durables.

No se ha hecho build ESP-IDF, prueba física, ni recorrido extremo a extremo API↔gateway↔nodo. La página local y funciones v3 están detrás de configuración experimental; no presentarlas como validadas en placa.