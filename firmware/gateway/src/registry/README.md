# Registro de nodos del gateway

## Flujo del prototipo

1. Obtener del nodo el `firmware_node_id` provisionado y la MAC STA mediante
   serial/etiqueta; confirmar qué placa corresponde al dispositivo SQL.
2. En la web registrar el gateway, guardar su clave de una sola lectura y
   asignar opcionalmente su ubicación física de montaje. Esa ubicación no se
   hereda de la ubicación/zona agronómica de los nodos.
3. En administración seleccionar gateway y nodo SQL, indicar el
   `firmware_node_id` y MAC STA verificados, y confirmar. No se vincula por RSSI
   ni por una MAC observada sin confirmación.
4. Con `CONFIG_TECLA_GATEWAY_WIRE_V3_RADIO=y` y credenciales locales, el gateway
   consulta `GET /api/gateway/v1/manifest` al conectarse y cada 60 s. Valida
   versión, gateway SQL ID, hashes, IDs y MAC unicast; NVS conserva atómicamente
   solo los hashes y la allowlist ID/MAC.
5. El gateway usa el snapshot autenticado más reciente si queda offline. Un
   error de red o JSON inválido conserva ese snapshot. Si NVS está corrupta, no
   se borra: v3 inicia sin bindings hasta que una respuesta válida lo reponga.
   Cambios del servidor llegan al gateway tras la siguiente consulta exitosa.

## Límites

El snapshot **no** almacena sensores, estados administrativos, intervalos,
límites ni calibración del manifiesto. La ruta v3 solo usa ID/MAC para
autorizar el emisor de radio; todavía no envía telemetría v3 a la API, no hace
heartbeat ni despacha órdenes. La opción está desactivada por defecto y no hay
build ESP-IDF ni prueba física en esta revisión. La ruta legacy v2 conserva su
allowlist estática.

La clave API se configura solo en `gateway_config.local.h`, excluido de Git,
junto con `TECLA_GATEWAY_SQL_ID`. La clave queda incorporada al binario de este
prototipo; trate la imagen como material sensible y rótela si se expone. No use
el header de ejemplo en una red pública: sus credenciales son placeholders. Para un servidor local temporal,
`TECLA_GATEWAY_API_BASE_URL` debe apuntar a una dirección accesible desde el
Wi-Fi del gateway, por ejemplo `http://192.168.x.y:PUERTO/api`; `localhost`
dentro del ESP32 no es el PC de desarrollo. En un despliegue público use HTTPS
con validación de certificado configurada.
