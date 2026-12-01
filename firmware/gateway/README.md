# Firmware del gateway

El gateway es un proyecto ESP-IDF independiente. Su ruta legacy v2 recibe
telemetría de los nodos 2 y 4 por ESP-NOW, valida el perfil y la MAC
configurada, encola hasta ocho tramas y usa `POST /api/lecturas`. La ruta v3
opcional usa asignaciones del manifiesto y una FIFO separada de hasta 64 frames;
ambas rutas siguen pendientes de validación con placa y ESP-IDF.

## Configuración

Copie `src/config/gateway_config.example.h` como
`src/config/gateway_config.local.h` y complete SSID, contraseña, canal y MAC
STA de los nodos legacy. Configure `TECLA_GATEWAY_API_BASE_URL` con `idf.py menuconfig`
en la sección **TECLA gateway**, o defínala en el header local. Déjela vacía
para iniciar el AP local y ESP-NOW sin conexión STA ni POST central. Para esta configuración inicial, router,
gateway y nodos deben usar el mismo canal Wi-Fi de 2.4 GHz (la plantilla usa
el canal configurado). El firmware consulta e imprime la MAC STA del gateway por UART. La MAC de cada nodo debe obtenerse por serial/etiqueta y comprobarse contra la placa. Una MAC no es autenticación criptográfica.

La base es la raíz del API, por ejemplo `https://servidor.example/api` (sin
usuario, contraseña, query ni fragmento). La ruta legacy concatena `/lecturas`
y publica en `/api/lecturas`. El receptor v3 experimental puede sincronizar
asignaciones con `GET /api/gateway/v1/manifest` cada 60 s: configure
`TECLA_GATEWAY_SQL_ID` y `TECLA_GATEWAY_API_KEY` en el header local (el secreto
nunca debe quedar en Git) y habilite `CONFIG_TECLA_GATEWAY_WIRE_V3_RADIO`.
El gateway comprueba `gateway_id`, hashes, `firmware_node_id` y MAC; registra
la lista ID/MAC en NVS y reemplaza la allowlist radio. Si no hay red usa el
último snapshot válido. Un snapshot corrupto no se borra ni se adopta; la
allowlist v3 arranca vacía y puede recuperarse al obtener un manifiesto válido.
No hay URL/IP central compilada por defecto. HTTPS y la validación del
certificado requieren configuración/validación ESP-IDF antes de uso de campo.

La FIFO de telemetría v2 está en RAM; los datos pendientes se pierden si se reinicia el gateway. El servidor local SoftAP WPA2 sirve `/` y `/api/nodes`, incluso si STA/Internet falta. `/api/nodes` muestra RSSI recibido, que no es estado de salud del nodo ni se envía en el JSON central. Ver `src/network/web_server/README.md` y `src/diagnostics/RSSI_SPEC.md`.

El endpoint local `/api/averages` existe, pero la ruta v2 actual no alimenta su caché; no representa promedios de las lecturas v2. No reemplaza ni guarda las lecturas originales. Este README se centra en la ruta v2.

## Ruta opcional ESP-NOW v3 y telemetría central

La opción `CONFIG_TECLA_GATEWAY_WIRE_V3_RADIO` sigue desactivada por defecto.
Al habilitarla, el gateway consulta el manifiesto autenticado cada 60 s, cambia
la allowlist de ID técnico + MAC y conserva hasta tres mapeos recientes en RAM
para resolver las tramas que ya estaban en cola. Cuando despierta un nodo, compara
los dos hashes del heartbeat: si difieren, envía `MANIFEST_CONFIG`; el nodo valida
las ranuras de su perfil, guarda la configuración/hash en NVS y devuelve
`MANIFEST_ACK`. El gateway espera un heartbeat con los hashes nuevos antes de
mandar una instrucción de medición. El código de slot y medición
del frame se traduce a `sensor_id` y `tipo_dato_id` SQL mediante la asignación
exacta del manifiesto; el nodo no recibe ni transmite IDs SQL. En este candidato
solo hay mapping para DHT22 (`dht22-1`, `gpio4`) y VEML7700
(`veml7700-1`, `i2c0:0x10`). SEN0193 queda fuera porque todavía no tiene driver
ADS1115 y calibración verificados.

El consumidor HTTP de v3 publica cada muestra cruda en `POST /api/lecturas` con
`time_quality: UNSYNCED`, `boot_id`, `seq`, uptime del nodo y ambos hashes del
manifiesto usado. La API contesta por lectura. El gateway retira la trama de la
FIFO únicamente tras una respuesta 200/201 íntegra que correlacione exactamente
cada par sensor/tipo con `accepted`, `duplicate` o `rejected`; una lectura
rechazada queda registrada por la API y no se reintenta como aceptada. Si falla
la red, la respuesta no coincide o el mapping es desconocido, conserva la cabeza
y reintenta después de 5 s. Por seguridad, una cabeza sin mapping puede detener
el envío central de tramas posteriores hasta que se resuelva; no se atribuye a
otro sensor. Esta cola de 64 tramas es RAM volátil: un reinicio pierde lo que
estuviera pendiente. El ACK de radio solo confirma la copia local al gateway,
no el ingreso central.

La media local de v3 se calcula aparte en RAM con las cinco muestras válidas
más recientes por serie y ventana máxima de cinco horas. No cambia el valor
crudo enviado a la API y se borra al reiniciar o al cambiar las revisiones de
mapeo. Los sensores en mantenimiento y las lecturas con salud inválida no se
envían como productivos; el gateway muestra el último reporte local, pero aún
no conserva un historial durable local de esos valores.

Nodo y gateway esperan el callback de envío ESP-NOW antes de iniciar otra trama.
El límite de espera es 500 ms; si vence, el siguiente envío queda bloqueado hasta
consumir el callback tardío o reiniciar el equipo. Ese callback confirma solo
recepción MAC y no reemplaza el ACK de aplicación. La máquina de estados común
`firmware/comun/operacion/espnow_tx_gate.c` tiene prueba host; el adaptador
FreeRTOS/ESP-IDF aún requiere compilación y validación en placa.

El transporte HTTP v3 y su mapping tienen pruebas host del módulo C, pero no se
han ejecutado dentro de ESP-IDF ni contra una API y MySQL reales. La opción v3
requiere configurar URL, ID SQL, secreto local individual y el modo v3. No se
debe presentar como prueba de radio/API física.

El nodo no descubre el gateway por sí solo: `node_config.local.h` fija la MAC STA
y el canal del gateway al que enviará sus anuncios. Si se usa más de un gateway,
la selección debe quedar provisionada y asignada explícitamente; la web no puede
cambiar la MAC ya compilada del nodo. No se habilita selección automática porque
RSSI o “el primero que contestó” no demuestra asignación ni identidad segura.

La web registra gateway con ubicación física opcional independiente de las
zonas de cultivo; después el operador vincula gateway↔nodo con nodo SQL,
`firmware_node_id` y MAC STA verificada. La API no mueve nodos entre gateways
sin revocar primero la asignación anterior. Los candidatos observados no se
generan automáticamente por la placa y no vinculan por sí solos.

Límites: la sincronización dinámica ID/MAC, el manifiesto v3, el POST central,
el sondeo y despacho HTTP de órdenes y la radio v3 no han pasado un build ESP-IDF ni prueba física. El snapshot NVS del
gateway conserva ID/MAC, no sensores ni el manifiesto completo; después de reiniciar
sin API no se debe medir con una asignación desconocida. Siguen pendientes heartbeat
central verificado en servidor, CCMP y una cola durable de lecturas. La ruta v2 conserva su allowlist estática 2/4.

## Mapa del código

- src/app/app_main.c coordina el arranque, la recepción y los servicios del gateway.
- src/radio/gateway_espnow_tx.c contiene el envío serializado y la espera del callback MAC.
- src/queue/ y src/commands/ contienen la cola durable y el puente de comandos.
- src/registry/ administra vínculos y la copia válida del manifiesto.
- src/telemetry/ transforma mensajes de medición y configuración.
- src/diagnostics/ mantiene RSSI, promedios y lecturas locales en RAM.
- src/network/web_server/local_server.c atiende rutas y datos locales.
- src/network/web_server/local_page.c contiene el HTML, CSS y JavaScript del panel local.

La definición del target está en src/CMakeLists.txt. Antes de mover una fuente, actualice esa lista y compruebe sus includes. La separación de módulos es incremental: app_main.c todavía coordina varias llamadas HTTP y conserva integración que requiere dividirse por etapas.