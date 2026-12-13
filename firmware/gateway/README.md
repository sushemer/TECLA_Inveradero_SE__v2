# Firmware del gateway

El gateway recibe datos por ESP-NOW, los muestra en una página local y puede comunicarse con la API. La opción actual está desactivada en la configuración predeterminada. El 7 de diciembre se observó recepción física parcial de tramas del nodo 4; la prueba no confirmó manifiesto válido ni envío a la API. Consulte el resultado registrado en Pruebas/Resultados.

## Estructura del proyecto

- `CMakeLists.txt`: entrada del proyecto ESP-IDF.
- `src/CMakeLists.txt`: lista explícita de fuentes que forman el firmware.
- `src/aplicacion/`: coordinación de arranque y tareas.
- `src/radio/`, `src/telemetria/`, `src/registro/` y `src/cola/`: recepción/envío, traducción, asignaciones y órdenes.
- `src/red/`: Wi-Fi, cliente API y página local.
- `src/diagnosticos/`: RSSI, promedios, caché local e indicador LED.
- `src/Kconfig.projbuild`: opciones de configuración de este proyecto.
- `src/configuracion/configuracion_gateway.ejemplo.h`: plantilla pública sin secretos.
- [Pruebas de la pasarela](../../Pruebas/Pasarela/README.md): pruebas en PC, separadas del build ESP-IDF.

El archivo local vigente para secretos es `src/configuracion/gateway_config.local.h`; `src/configuracion/gateway_config.h` es un archivo local anterior que el firmware no incluye. Ambos quedan fuera del repositorio para evitar publicar credenciales por accidente.

## Configuración

Desde `firmware/gateway`, ejecute `idf.py menuconfig`:

- **Wi-Fi y canales:** país, canal inicial si el router no está conectado y tiempos de reintento.
- **Punto de acceso local (SoftAP):** nombre de la red del gateway y máximo de equipos conectados.
- **Servidor central:** ID numérico del gateway y dirección base del API.
- **Comunicación con nodos:** activar ESP-NOW. El intervalo se asigna por nodo en el manifiesto (30–65535 segundos).
- **Cadencia por batería de los nodos:** configurar cortes e intervalos por nivel de batería.
- **Promedios locales de lecturas:** elegir ventana, mínimo para recortar extremos y caducidad.
- **Indicador RGB:** activado por defecto; brillo inicial 64/255, ajustable entre 8 y 96.

El C5 usa una tabla `Single factory app (large)` de 1.5 MB, sin OTA. Está definida en `sdkconfig.defaults` porque la aplicación supera 1 MB; conserva las posiciones y el tamaño de NVS.

La clave del SoftAP y la del API van en `firmware/gateway/src/configuracion/gateway_config.local.h`, excluido de Git. Si no existe, copie allí `configuracion_gateway.ejemplo.h` y edite `TECLA_GATEWAY_LOCAL_AP_PASSWORD` y `TECLA_GATEWAY_API_KEY`. No ponga claves en `menuconfig` ni en la plantilla.

El firmware no lee `.env`; incorpora la clave al binario. Cambiarla requiere recompilar y grabar el gateway.

El nombre y la contraseña del router se guardan desde la página local, sin recompilar. La dirección del API puede cambiarse ahí; también se guarda en NVS. La página está en `http://192.168.4.1/`. El gateway sigue el canal del router; sin conexión usa el canal de respaldo.

Para enviar al API, configure su URL e ID en `menuconfig`, agregue la clave al archivo local y vincule los nodos en el servidor. Active `CONFIG_TECLA_GATEWAY_ESPNOW_NODES_ENABLE`. Sin un manifiesto o vínculo de prueba, el gateway no tiene nodos autorizados. La ruta heredada envía a `/api/lecturas`; la actual sincroniza asignaciones con `/api/gateway/v1/manifest`.

Las FIFO de telemetría heredada y actual están en RAM; los datos pendientes se pierden si se reinicia el gateway. El servidor local SoftAP WPA2 sirve `/` y `/api/nodes`, incluso si STA/Internet falta. `/api/nodes` muestra RSSI recibido, que no es estado de salud del nodo ni se envía en el JSON central. Ver `src/red/servidor_web/README.md` y `src/diagnosticos/especificacion_rssi.md`.

El endpoint local `/api/averages` se alimenta con lecturas recibidas por la ruta actual; la ruta heredada no alimenta ese agregado. El promedio es volátil, no reemplaza las lecturas originales y se pierde al reiniciar. Este README documenta ambas rutas, con la actual como objetivo para equipos nuevos.

El LED RGB direccionable de la placa puede mostrar arranque, estado Wi‑Fi/API y actividad de radio/HTTP. Su tabla de colores, significado y brillo se documentan en [`src/README.md`](src/README.md#led-rgb-de-estado). El pin de datos está conectado a GPIO27 en esta placa; las LED rojas de alimentación/carga son independientes.

## Ruta actual de radio y telemetría central (identificador interno v3)

La opción `CONFIG_TECLA_GATEWAY_ESPNOW_NODES_ENABLE` sigue desactivada por defecto.
Al habilitarla, el gateway consulta el manifiesto autenticado cada 60 s, cambia
la allowlist de ID técnico + MAC y conserva hasta tres mapeos recientes en RAM
para resolver las tramas que ya estaban en cola. Cuando despierta un nodo, compara
los dos hashes del heartbeat: si difieren, envía `MANIFEST_CONFIG`; el nodo valida
las ranuras de su perfil, guarda la configuración/hash en NVS y devuelve
`MANIFEST_ACK`. El gateway espera un heartbeat con los hashes nuevos antes de
mandar una instrucción de medición. El código de slot y medición
del frame se traduce a `sensor_id` y `tipo_dato_id` SQL mediante la asignación
exacta del manifiesto; el nodo no recibe ni transmite IDs SQL. En este candidato
hay mappings para DHT22 (`dht22-1`, `gpio4`), VEML7700
(`veml7700-1`, `i2c0:0x10`) y las cuatro entradas SEN0193 (`sen0193-1..4`,
`ads1115:a0..a3`). Los mV de SEN0193 quedan en el log local del nodo. El
gateway recibe únicamente el porcentaje estimado validado; no convierte mV ni
decide si la sonda está conectada. Las mediciones que no pasan calibración y
validación no se envían como humedad.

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

La media local de la ruta actual se calcula en RAM desde la primera muestra válida.
Por defecto conserva cinco muestras recientes por serie y cada una vence tras
cinco cadencias anunciadas por el nodo. En `menuconfig` se pueden ajustar la
ventana (3–5), el mínimo para excluir extremos y la caducidad (1–24 cadencias).
Con menos muestras que el mínimo se promedian todas; al alcanzar el mínimo se
excluye una mínima y una máxima. La tabla muestra recibidas/usadas/excluidas.
No cambia el valor crudo enviado a la API y se borra al reiniciar o cambiar el mapeo. Las
lecturas de diagnóstico de mantenimiento se conservan aparte en una caché RAM
local, con límite y caducidad; no se promedian ni se envían a la API central.
Sensores inactivos/retirados y lecturas inválidas no se presentan como datos
productivos.

La cadencia por batería usa los mismos símbolos Kconfig en gateway y nodos; los
valores deben coincidir en todos los binarios de la instalación. Por defecto:
más de 50% → 10 min; más de 25% hasta 50% → 20 min; más de 10% hasta 25% →
40 min; 10% o menos → 60 min. Los cortes e intervalos se pueden ajustar en
`menuconfig`; el intervalo efectivo no será menor que el configurado por el
servidor. La API y el protocolo aceptan intervalos enteros de 30 a 65535 s. Las
cadencias configuradas por debajo de 600 s se conservan como pruebas explícitas;
las demás respetan la política de batería. El porcentaje es una
estimación; ajustar cortes no calibra la medición.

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
del gateway al que enviará sus anuncios. En el protocolo actual conserva en NVS
el último canal confirmado y, si no recibe respuesta, busca dentro del rango
regional configurado. Si cambia el país, debe recompilarse el código de país y
rango permitido en gateway y nodos. Si se usa más de un gateway,
la selección debe quedar provisionada y asignada explícitamente; la web no puede
cambiar la MAC ya compilada del nodo. No se habilita selección automática porque
RSSI o “el primero que contestó” no demuestra asignación ni identidad segura.

La web registra gateway con ubicación física opcional independiente de las
zonas de cultivo; después el operador vincula gateway↔nodo con nodo SQL,
`firmware_node_id` y MAC STA verificada. La API no mueve nodos entre gateways
sin revocar primero la asignación anterior. Los candidatos observados no se
generan automáticamente por la placa y no vinculan por sí solos.

Límites: se observó recepción de radio del nodo 4 y ACK de copia local al
gateway, pero no se validaron en esa prueba el manifiesto, los cambios de
estado, el POST central ni una fila en la web. El transporte HTTP v3 y el
despacho de órdenes aún necesitan una prueba ESP-IDF/API completa. El snapshot
NVS conserva el manifiesto compacto validado; después de reiniciar sin API, usa
esa última copia, que puede estar desactualizada y no autoriza comandos offline.
Siguen pendientes heartbeat central verificado en servidor, CCMP y una cola
durable de lecturas. La ruta heredada (identificador interno v2) conserva su
allowlist estática 2/4.

## Mapa del código

- src/aplicacion/inicio_gateway.c coordina el arranque, la recepción y los servicios del gateway.
- src/radio/envio_espnow_gateway.c contiene el envío serializado y la espera del callback MAC.
- src/cola/ y src/comandos/ contienen la cola de órdenes y el puente de comandos.
- src/registro/ administra vínculos y la copia válida del manifiesto.
- src/telemetria/ transforma mensajes de medición y configuración.
- src/diagnosticos/ mantiene RSSI, promedios y lecturas locales en RAM.
- src/red/servidor_web/servidor_local.c atiende rutas y datos locales.
- src/red/servidor_web/pagina_local.c contiene el HTML, CSS y JavaScript del panel local.

La definición del target está en src/CMakeLists.txt. Antes de mover una fuente, actualice esa lista y compruebe sus includes. La separación de módulos es incremental: inicio_gateway.c todavía coordina varias llamadas HTTP y conserva integración que requiere dividirse por etapas.
