# Estructura del gateway

`src/CMakeLists.txt` registra el componente ESP-IDF. `aplicacion/inicio_gateway.c` coordina el arranque y las tareas. El firmware conserva un formato de radio heredado y otro actual; sus identificadores internos no son versiones del equipo ni perfiles de sensores.

## Convención de nombres

Las carpetas, archivos nuevos y comentarios explicativos se nombran en español. Se conservan los nombres que forman interfaces técnicas: funciones `tecla_gateway_*`, campos JSON/wire, opciones `CONFIG_*`, tipos de C como `float`, nombres de ESP-IDF y códigos del protocolo. No se renombran en bloque porque otras partes del gateway, el nodo o la API dependen de ellos.

| Ruta | Función y estado |
|---|---|
| `aplicacion/inicio_gateway.c` | El receptor heredado conserva compatibilidad. La ruta de radio actual, desactivada por defecto, valida identidad/manifiesto y coordina telemetría HTTP, órdenes, RSSI, promedios y página local. La presencia de código no equivale a una compilación ESP-IDF o una prueba física; no se ha probado una flota mixta. |
| `registro/registro_gateway.c/.h` | Lista ID técnico + MAC, usada para la lista de equipos autorizados por radio. |
| `registro/cache_manifiesto_gateway.c/.h` | Copia compacta con revisiones, nodos, sensores, ranuras y tipos SQL. `cache_manifiesto_gateway_nvs.*` la valida y guarda completa en NVS; no confundir con la lista ID/MAC. |
| `cola/cola_comandos.c/.h` | FIFO durable de órdenes en NVS; el consumidor consulta estado, autorización y despacho, transmite por radio, espera ACK y reporta resultados. Solo transmite con autorización reciente. |
| `diagnosticos/monitor_rssi.c/.h` | RSSI por trama en RAM, separado de los datos ambientales. |
| `diagnosticos/promedio_lecturas.c/.h` | Calcula una media RAM desde la primera muestra válida y usa hasta las cinco más recientes por nodo/ranura/medición. Cada muestra vence tras cinco intervalos informados por el nodo; desde tres se excluye una mínima y una máxima. No guarda ni envía agregados. |
| `diagnosticos/cache_telemetria.c/.h` | Conserva hasta 16 lecturas individuales de diagnóstico local por cinco horas; cuando se llena, retira la más antigua y conserva la nueva. Solo usa RAM y se pierde al reiniciar; filtra con el manifiesto exacto. |
| `red/servidor_web/servidor_local.c/.h` | Sirve la página local `/`, `/api/nodes`, `/api/averages`, `/api/local-readings` y la configuración de red. Muestra inventario, capacidades declaradas, últimos reportes, gestión, RSSI, medias y lecturas diagnósticas locales. |
| `telemetria/puente_telemetria.c/.h` | Verifica la revisión, relaciona ranura con sensor/tipo SQL del manifiesto y prepara el envío de lecturas crudas a la API. |
| `red/url_api_gateway.c/.h` | Construye la dirección central desde una base configurable localmente. |
| `red/configuracion_red_gateway.c/.h` | Guarda SSID/clave del router y URL base en NVS. La página no permite cambiar el ID SQL ni la clave individual del gateway. |
| `red/politica_reintento_wifi.c/.h` | Define la espera escalonada para reconectar al router. Por defecto: 60, 120, 240 y después cada 300 s; base y máximo se ajustan en `menuconfig`. No reinicia el microcontrolador por perder Wi-Fi. |
| `diagnosticos/indicador_estado.c/.h` | Controla la LED RGB direccionable de la placa C5. Una tarea propia muestra estados y destellos; no ejecuta RMT desde callbacks de radio o Wi-Fi. Se puede apagar y ajustar el brillo en `menuconfig`. |

## LED RGB de estado

La placa Waveshare ESP32-C5-WIFI6-KIT usa la LED direccionable WS2812B de GPIO27. El indicador no es la LED roja de alimentación/carga: esa otra LED no la controla este firmware. El patrón es:

| Color/patrón | Significado |
|---|---|
| Azul, un pulso de 180 ms cada dos segundos | El gateway sigue en su etapa de arranque. |
| Ámbar, dos destellos de 120 ms separados por 160 ms; se repiten cada dos segundos | Está intentando conectarse al router Wi‑Fi. |
| Amarillo/ámbar, un pulso de 160 ms cada dos segundos | El router está conectado y el gateway espera una respuesta del API central. |
| Rojo, dos destellos de 140 ms separados por 160 ms; se repiten cada dos segundos | No hay conexión entre el gateway y el router Wi‑Fi. El punto de acceso local puede seguir disponible. |
| Morado fijo | Modo solo local: no hay credenciales de router o el API central está desactivado. |
| Verde fijo | El API respondió HTTP 2xx en los últimos cinco minutos. No garantiza que cada lectura individual haya sido aceptada; la respuesta por lectura y sus registros son la confirmación. |
| Naranja, tres destellos de 100 ms; empiezan con 220 ms entre sí y se repiten cada dos segundos | El servidor respondió con un estado HTTP no exitoso, por ejemplo por credenciales o configuración. |
| Magenta, dos destellos de 140 ms separados por 160 ms; se repiten cada dos segundos | Falló la petición HTTP o el API respondió con HTTP 5xx. No demuestra por sí solo una caída total de Internet. |
| Cian, destello de 180 ms | Entró una trama ESP‑NOW a la cola de recepción. Todavía puede fallar la validación o el procesamiento posterior. |
| Azul claro, destello de 180 ms | El gateway inició una petición HTTP al API central; el destello no indica su resultado. Después vuelve a mostrar el último estado de red/API. |

El brillo inicial es 64/255 y puede ajustarse entre 8 y 96 en `menuconfig` → `TECLA gateway` → `Indicador RGB del gateway`. Las señales de actividad de radio y HTTP sustituyen temporalmente el color de estado durante 180 ms; después se recupera el estado de red/API. La opción también permite apagarlo o sustituir la placa; GPIO27 corresponde al cableado fijo de esta placa.

Para dejar visible el LED en el invernadero, puede ponerse una ventana pequeña de vidrio o acrílico sobre él. Deje espacio alrededor y no selle la placa completa: el vidrio no vuelve impermeable al gateway y una caja cerrada sin protección adecuada puede acumular condensación. No cubra la antena ni los conectores.

La radio del gateway comparte un solo canal entre router Wi‑Fi, punto de acceso local y ESP‑NOW. Al conectarse, sigue automáticamente el canal actual del router; los peers ESP‑NOW usan el canal actual de la radio. Si pierde Wi‑Fi, vuelve al canal de respaldo e intenta reconectar con espera escalonada. Los valores iniciales son 60 s, 2 min, 4 min y después cada 5 min; se ajustan en `menuconfig` mediante pausa inicial y máximo. El gateway no se reinicia por perder Wi‑Fi. Los nodos prueban primero el último canal donde recibieron una respuesta válida y, si no funciona, recorren el rango permitido configurado para el país; guardan el nuevo canal en NVS al recibir una respuesta correlacionada. Cambiar el router dentro del mismo país no requiere reprogramar los nodos, si el canal nuevo está dentro del rango regional configurado. Si cambia el país, configure el mismo código regulatorio en gateway y nodos y vuelva a compilar. Al seguir el canal del router, el punto de acceso local también puede cambiar de canal; algunos teléfonos reconectan solos y otros requieren reconexión manual. Guardar nuevas credenciales desde la página local reinicia el gateway para aplicarlas.

## Cadencia si se reinicia un equipo

Mientras el gateway permanece encendido, calcula si toca una muestra con el tiempo monotónico de la última telemetría recibida. Si reinicia solo el nodo, el gateway conserva ese dato en RAM y puede responder que todavía no toca medir. Si se reinicia el gateway, pierde la hora monotónica y el último reporte local; por diseño acepta una muestra de recuperación en el primer rendezvous. El heartbeat trae el porcentaje de batería disponible y el gateway usa ese valor para decidir el intervalo posterior. Esta primera muestra puede adelantarse a la cadencia anterior; evita dejar el monitoreo detenido hasta completar una espera de 60 minutos. No se guarda un vencimiento absoluto en NVS porque no hay un reloj confiable que permita medir el tiempo durante un apagado total.

## Flujo y límites

Con `CONFIG_TECLA_GATEWAY_ESPNOW_NODES_ENABLE=y`, gateway consulta manifiesto cada 60 s cuando hay STA; el snapshot completo validado queda en NVS. El nodo despierta, anuncia capacidades/heartbeat, espera ventana de gestión y mide solo si recibe `SAMPLE_REQUEST`. No se contacta por radio a nodos dormidos. Los comandos pasan por status→lease→dispatch de servidor y FIFO durable local antes de radio; APPLIED/REJECTED requiere ACK de aplicación correlacionado. Una orden recibida por gateway o callback MAC no significa que el nodo la haya aplicado.

La página local muestra si el registro viene de API, última copia válida o respaldo. Un nodo sin reporte no se presenta como desconectado. El promedio aparece desde la primera muestra válida; `menuconfig` permite elegir una ventana de 3–5 y el mínimo para recortar extremos. Por defecto usa hasta cinco muestras y, desde tres, excluye una mínima y una máxima. La caducidad también se configura como cantidad de cadencias anunciadas por cada nodo. Se pierde al reiniciar. El caché de mantenimiento es de hasta 16 lecturas y cinco horas, solo local; al llenarse retira la más antigua y conserva la nueva. La FIFO raw de telemetría central tiene 64 frames en RAM. Si se llena, conserva la lectura que ya se está enviando, elimina la más antigua que sigue esperando y admite la nueva; la página muestra cuántas se retiraron. Los buffers de telemetría, RSSI, reportes, medias y mantenimiento no son durables y se pierden al reiniciar.

En este checkout no se ha hecho un build ESP-IDF vigente del gateway ni un recorrido extremo a extremo API↔gateway↔nodo. El 7 de diciembre de 2026 sí se observó una recepción ESP-NOW limitada del Nodo 4 en un C5, pero el informe no identifica el commit/binario que ejecutaba el C5; quedó como candidato sin vincular y sin manifiesto válido. Consulta [el resultado de radio](../../../Pruebas/Resultados/Nodo4_C5_radio_2026-12-07.md). Esa prueba no valida la página local ni la ruta de radio del código actual en una placa.
