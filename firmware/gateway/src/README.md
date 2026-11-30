# Estructura del gateway

`src/CMakeLists.txt` registra el componente ESP-IDF y `app/app_main.c` coordina Wi-Fi, ESP-NOW, recepción legacy v2, recepción v3 opcional, consulta del manifiesto y servidor web local.

| Ruta | Función y estado |
|---|---|
| `app/app_main.c` | V2 recibe datos y los manda al endpoint legacy. V3 opcional valida ID+MAC, responde al aviso de nodo despierto y mantiene una FIFO temporal RAM de 64 tramas; actualiza RSSI, reporte local y promedio ambiental. |
| `registry/gateway_registry.c/.h` | Última asignación v3 de ID técnico + MAC, hash de manifiesto/asignación; se persiste en NVS. No incluye el inventario completo de sensores. |
| `queue/command_queue.c/.h` | Cola durable de comandos NVS. Inicializada pero sin flujo HTTP lease/dispatch → radio → ACK terminal integrado. |
| `diagnostics/rssi_monitor.c/.h` | RSSI por paquete en RAM, independiente de datos ambientales. |
| `diagnostics/reading_average.c/.h` | Promedio en RAM de las cinco muestras ambientales válidas más recientes por serie, con ventana de cinco horas y mínimo cinco. Filtra por capability declarada o asignación vigente del manifiesto. |
| `network/web_server/local_server.c/.h` | Panel local `/`, `GET /api/nodes`, `GET /api/averages` y configuración de red. Muestra lista vinculada, sensores asignados, último reporte, etapa de instrucción y RSSI sin inferir conexión actual. |
| `network/gateway_api_url.c/.h` | Construye URL central a partir de una base configurable. |
| `network/gateway_network_settings.c/.h` | Guarda URL base y credenciales de red localmente en NVS; la URL por sí sola no prueba conectividad. |
| `diagnostics/telemetry_cache.c/.h` | Fuente experimental, excluida del CMake activo. |

## Direcciones del intercambio y límites

Con Kconfig v3 activado, gateway consulta `GET /api/gateway/v1/manifest` cada 60 s mientras tiene STA conectada y aplica la lista explícita ID/MAC. La consulta es gateway → API. La lista NVS de último recurso contiene identidad y MAC; el inventario de sensores del API se muestra cuando se obtiene el manifiesto, pero no se guarda en esa copia local.

Con ambas opciones Kconfig v3 activadas, el nodo anuncia capacidades al despertar y envía HEARTBEAT repetido durante una ventana de gestión de hasta 5 s. El gateway verifica el par ID+MAC de la lista y responde por unicast `SAMPLE_REQUEST` o `SAMPLE_SKIP`; una repetición idéntica del HEARTBEAT recibe la misma respuesta. El nodo confirma la instrucción con boot/seq correlacionados y solo mide después de recibir `SAMPLE_REQUEST`. No se intenta contactar por radio a nodos dormidos. La política usa el modo que reporta el nodo, respeta el estado administrativo y la cadencia de lectura del manifiesto vigente, y usa el último intervalo reportado si no hay manifiesto. Una orden recibida por radio sigue sin ser un ACK de lectura.

La página local muestra la vinculación ID/MAC, inventario API disponible, capacidades declaradas por firmware, RSSI, último reporte, instrucción/ACK y promedio. El promedio usa hasta las cinco muestras válidas más recientes por sensor/medición, necesita cinco para mostrar una media y caduca a las cinco horas. Si el manifiesto no está disponible tras reinicio, se conserva ID/MAC, pero no asignación detallada de sensores. La cola de tramas raw tiene capacidad 64 y es volátil; al llenarse, el gateway responde NACK para aplicar backpressure, pero conserva la medición recibida en sus diagnósticos/promedio local. No hay consumidor de ingestión v3 a API; al llenarse la cola raw no se preservan muestras nuevas para entrega central. Promedios, reportes y RSSI no sobreviven reinicio. V3 permanece desactivado por defecto y la ruta v2 legacy se mantiene aparte.

No hay build ESP-IDF, prueba de radio ni prueba física confirmada en este bloque. No presentar el flujo completo como verificado.
