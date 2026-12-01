# Interfaz local del gateway

La página `/` es un panel de diagnóstico servido por el SoftAP del gateway. Es distinta de la web central y se puede abrir sin Internet mientras el teléfono o computadora estén conectados al punto de acceso.

## Rutas

| Ruta | Contenido |
|---|---|
| `/` | Registro disponible, último reporte, capacidades, manifiesto de sensores, instrucción/ACK, RSSI, promedio RAM, lecturas locales de sensores en mantenimiento y ajustes de red. |
| `/api/nodes` | Fuente del registro (manifiesto actual, último manifiesto válido, respaldo compilado o snapshot inválido), IDs/MAC, sensores asignados, capacidades declaradas, último reporte, gestión y RSSI. Reportes, capacidades y RSSI son volátiles. |
| `/api/averages` | Promedio aritmético de las cinco lecturas válidas más recientes por nodo/ranura/medición, dentro de cinco horas; con menos de cinco solo muestra el conteo. |
| `/api/local-readings` | Hasta 16 lecturas individuales de sensores en mantenimiento, edad y contadores. Viven en RAM local cinco horas; no se envían al API central. |
| `/api/config/network` | Consultar o actualizar Wi-Fi y URL base de API. Las claves no se devuelven en GET. |

La edad del RSSI y del último paquete no confirma si el nodo sigue conectado. La página muestra “sin reporte” cuando no recibió una trama en este arranque. Las capacidades que anuncia el firmware tampoco confirman que un sensor esté físicamente conectado.

## Manifiesto, registro y solicitudes de lectura

Con `CONFIG_TECLA_GATEWAY_WIRE_V3_RADIO=y`, el gateway consulta `GET /api/gateway/v1/manifest` al iniciar su consumidor y cada 60 segundos cuando la conexión central está disponible. Valida el snapshot, lo guarda completo en NVS antes de usarlo y utiliza la lista explícita de ID técnico + MAC y el mapping de sensores. La copia local incluye hashes, estados, intervalos, sensor SQL, ranura y tipos SQL. Tras reiniciar, si existe una copia válida, puede identificar los nodos/sensores aunque la API esté fuera de línea; la copia puede quedar desactualizada. Una copia inválida hace que el gateway falle cerrado. No vincula nodos por RSSI ni por una MAC observada.

El gateway también consulta órdenes por status/lease/dispatch y las procesa por una FIFO NVS. La cola solo transmite cuando el servidor autoriza un intento reciente. La solicitud de lectura por radio se responde cuando un nodo vinculado despierta y anuncia que escucha: `SAMPLE_REQUEST` o `SAMPLE_SKIP`. El nodo confirma la instrucción y mide solo después de una solicitud válida. El gateway no despierta a un nodo dormido. La página separa instrucción, respuesta del nodo y lectura recibida. El callback de envío ESP-NOW es de capa MAC; el ACK de aplicación confirma la etapa real.

## Promedios, lecturas locales y límites

El promedio ambiental agrupa por nodo, ranura, medición y hashes del manifiesto. Solo usa sensores administrativos operativos y lecturas con salud `FUNCIONANDO`; requiere cinco muestras válidas distintas en cinco horas. RSSI y valores de mantenimiento quedan fuera. No reemplaza ni borra las muestras originales y se pierde al reiniciar.

El caché local de mantenimiento solo acepta una lectura cuando el nodo está operativo y el manifiesto exacto marca el sensor `EN MANTENIMIENTO`. Conserva hasta 16 valores individuales por cinco horas, muestra salud y desbordamientos, y no usa NVS ni el API central. El ACK de radio confirma la copia temporal del frame en la FIFO raw de 64 tramas, no la persistencia después de reiniciar. El caché, los reportes locales, RSSI y promedio se borran al reiniciar.

El servidor local inicia antes de esperar STA. AP y ESP-NOW deben operar en el mismo canal; si el router fuerza uno incompatible, el gateway pausa central para conservar la radio local. V3 está desactivado por defecto. La ruta HTTP/radio está integrada en código detrás de Kconfig, pero aún no hay build ESP-IDF, prueba en ESP32 ni verificación extremo a extremo en este checkout.

## Separación del servidor y la página

local_server.c contiene el servidor HTTP, las rutas y el estado en memoria. local_page.c conserva el HTML, CSS y JavaScript del panel, y local_page.h expone el recurso al manejador de ruta. Ambos fuentes están registrados en firmware/gateway/src/CMakeLists.txt.
