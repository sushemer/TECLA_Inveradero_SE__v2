# Firmware del gateway

El gateway es un proyecto ESP-IDF independiente. Recibe telemetría de los
nodos 2 y 4 por ESP-NOW, valida el perfil y la MAC configurada, encola hasta
ocho tramas, convierte mediciones al contrato de `POST /api/lecturas` y envía
ACK únicamente cuando la API responde 2xx. Las tramas repetidas ya aceptadas
se confirman sin volver a insertarlas mientras el gateway siga encendido.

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

La web registra gateway con ubicación física opcional independiente de las
zonas de cultivo; después el operador vincula gateway↔nodo con nodo SQL,
`firmware_node_id` y MAC STA verificada. La API no mueve nodos entre gateways
sin revocar primero la asignación anterior. Los candidatos observados no se
generan automáticamente por la placa y no vinculan por sí solos.

Límites: la sincronización dinámica ID/MAC solo está disponible con v3 y no ha
pasado un build ESP-IDF ni prueba física. El snapshot no conserva sensores ni
el manifiesto completo. La ruta v3 recibe/ACKea en una cola RAM, pero todavía
no la ingiere por API v1; tampoco hay heartbeat, consumidor HTTP de comandos,
ACK de aplicación nodo, CCMP ni cola durable de lecturas. La ruta v2 central
sigue en `POST /api/lecturas` y conserva su allowlist estática 2/4.
