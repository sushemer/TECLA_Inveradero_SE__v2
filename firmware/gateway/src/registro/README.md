# Registro de nodos y copia local del manifiesto

## Flujo del prototipo

1. Obtener del nodo su `firmware_node_id` provisionado y la MAC STA mediante serial/etiqueta; confirmar qué placa corresponde al dispositivo SQL.
2. En la web registrar el gateway, guardar su clave de una sola lectura y, si se desea, asignar la ubicación física donde se monta. Esa ubicación no se hereda de la zona agronómica de los nodos.
3. En administración seleccionar el gateway y el nodo SQL, indicar el `firmware_node_id` y la MAC STA verificados, y confirmar. El gateway no se vincula automáticamente por RSSI ni por una MAC observada.
4. Con `CONFIG_TECLA_GATEWAY_ESPNOW_NODES_ENABLE=y` y credenciales locales, el gateway consulta `GET /api/gateway/v1/manifest` al conectarse y cada 60 s. Valida versión, gateway SQL ID, hashes, nodos, IDs, MAC unicast, estados, intervalos, sensores y tipos de dato.
5. Tras una respuesta completa y validada, el gateway guarda el manifiesto compacto en NVS antes de publicarlo en RAM. La página local muestra el registro del servidor; el mapeo v3 usa `sensor_id` y tipo de dato SQL del manifiesto para traducir las ranuras del firmware.
6. Si se reinicia o pierde internet, carga la última copia válida y puede seguir identificando los nodos/sensores conocidos y mostrando datos recibidos localmente. La copia puede estar desactualizada hasta el próximo GET exitoso; el servidor sigue validando cada lectura que recibe.

## Formato y comportamiento de la copia local

- El formato NVS `TGMC` tiene versión 1, tamaño fijo de 3060 bytes y CRC-32. Incluye el ID del gateway al que pertenece, hashes del manifiesto/asignaciones, nodos y MAC, estados administrativos, intervalos, sensor SQL, ranura de firmware y mapa de tipos de dato SQL.
- Se escribe una sola clave NVS y solo cuando cambia el registro o alguno de sus hashes. Si no hay espacio, falla la escritura y el gateway conserva el estado previo en RAM. Una respuesta HTTP fallida, incompleta o inválida nunca reemplaza la copia previa.
- ESP-IDF admite blobs de este tamaño, pero al actualizar necesita espacio para las versiones anterior y nueva; además, Wi-Fi y otros componentes usan la partición NVS. Debe verificarse el espacio disponible en el equipo/configuración real antes de darlo por validado ([guía de NVS](https://docs.espressif.com/projects/esp-idf/en/v5.5/esp32/api-reference/storage/nvs_flash.html), [consideraciones de NVS y sistema de archivos](https://docs.espressif.com/projects/esp-idf/en/v5.5/esp32/api-guides/file-system-considerations.html)).
- Una copia corrupta, de otra versión o de otro gateway se conserva sin borrar. El gateway falla cerrado y no usa el antiguo registro ID/MAC como sustituto, porque podría reactivar una asignación revocada.
- En la primera actualización desde el formato antiguo, que solo guardaba IDs/MAC, ese registro se acepta temporalmente para descubrimiento. No tiene mapeo de sensores y no habilita traducir telemetría hasta sincronizar un manifiesto válido.
- Para ocupar menos NVS, la página reconstruye los nombres de ranuras que este firmware conoce. Una ranura desconocida se muestra con su código, sin inventar sensor ni canal.
- La copia no almacena lecturas, promedios, RSSI, credenciales ni órdenes. Las lecturas pendientes y los promedios siguen siendo volátiles en RAM; la media se muestra desde la primera muestra válida. `menuconfig` define el tamaño de ventana (3–5), el mínimo para recortar extremos y la caducidad (1–24 cadencias del nodo). Por defecto conserva hasta cinco muestras, usa todas con menos de tres y desde tres recorta una mínima y una máxima.
- Esta copia de configuración no autoriza comandos offline. El consumidor HTTP→FIFO NVS→ESP-NOW y el reporte de ACK están conectados en el código v3; cada envío sigue requiriendo autorización reciente del servidor. La integración permanece desactivada por defecto y no tiene prueba ESP-IDF/hardware de extremo a extremo.

## Configuración y límites de la prueba

La comunicación ESP-NOW con nodos está desactivada por defecto; la ruta heredada mantiene una lista estática aparte. El ID SQL del gateway se configura en `menuconfig > TECLA gateway > Servidor central`; la clave individual del API se guarda en `src/configuracion/gateway_config.local.h`, excluido de Git. La dirección inicial del API se define en `menuconfig` y puede cambiarse desde la página local. Para un servidor local temporal, use una dirección accesible desde el Wi-Fi del gateway, por ejemplo `http://192.168.x.y:PUERTO/api`; `localhost` dentro del ESP32 no es el PC de desarrollo. Para un servidor público se requiere HTTPS con validación de certificado configurada.

En este prototipo la clave queda incorporada al binario: si se expone, debe rotarse. El CRC detecta daños accidentales de la copia NVS, pero no autentica un flash manipulado físicamente. No uses credenciales reales en el header de ejemplo.

Prueba host del formato: `Pruebas/Pasarela/Registro/prueba_cache_manifiesto.c`. No se ha ejecutado una compilación ESP-IDF ni una prueba en ESP32 para esta copia; tampoco se afirma todavía el recorrido completo de órdenes.
