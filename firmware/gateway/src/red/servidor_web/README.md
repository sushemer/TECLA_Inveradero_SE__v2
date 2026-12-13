# Interfaz local del gateway

La página `/` es un panel de diagnóstico servido por el SoftAP del gateway. Es distinta de la web central y se puede abrir sin Internet mientras el teléfono o computadora estén conectados al punto de acceso.

## Rutas

| Ruta | Contenido |
|---|---|
| `/` | Pestañas Resumen y Detalle por nodo. El resumen muestra nodos y promedios separados por nodo/sensor/medición; el detalle incluye inventario técnico por ID lógico, instrucción/ACK, RSSI, lecturas locales de mantenimiento y ajustes de red. |
| `/api/nodes` | Fuente del registro (manifiesto actual, último manifiesto válido, respaldo compilado o snapshot inválido), IDs/MAC, sensores asignados, capacidades declaradas, último reporte, gestión y RSSI. Reportes, capacidades y RSSI son volátiles. |
| `/api/averages` | Media RAM por nodo/ranura/medición: usa lo disponible desde 1 muestra; el mínimo para recortar extremos y el máximo de muestras se configuran en `menuconfig`. Por defecto, desde 3 excluye una mínima y una máxima. La caducidad también se configura como número de intervalos informados por el nodo. |
| `/api/local-readings` | Hasta 16 lecturas individuales de sensores en mantenimiento, edad y contadores. Viven en RAM local cinco horas; no se envían al API central. |
| `/api/config/network` | Consultar o actualizar Wi-Fi y URL base de API. GET también informa la MAC STA actual del gateway (`gateway_sta_mac`), usada para ESP-NOW; las claves no se devuelven. |

La edad del RSSI y del último paquete no confirma por sí sola si el nodo sigue conectado. La página compara la edad con el intervalo esperado de reporte más una tolerancia proporcional del 20%, sin mínimo fijo; para 30 s, el vencimiento ocurre a los 36 s. El resumen muestra una sola cuenta regresiva hasta la siguiente comunicación en la columna “Señal”; el detalle por nodo conserva la edad del último reporte. Usa lectura si el último reporte lo marcó operativo; en mantenimiento/inactivo usa gestión. Sin reporte, recurre al intervalo de gestión del manifiesto y, si no existe, a 600 s provisional. “Aún no reporta en este arranque” no prueba que el nodo esté apagado. Las capacidades que anuncia el firmware tampoco confirman que un sensor esté físicamente conectado.

## Organización de la página local

La pestaña **Resumen** muestra una fila por nodo con estado informado, modo e intervalo esperado, batería, señal y mediciones recientes. La columna **Señal** contiene una sola cuenta regresiva hasta el próximo reporte; el detalle por nodo conserva la antigüedad del último reporte. No muestra pines ni canales. Debajo presenta promedios por nodo, sensor y medición; no combina variables o nodos distintos. La media aparece desde la primera muestra válida y la tabla indica cuántas muestras incluye, hasta el límite configurado (por defecto, cinco).

La pestaña **Detalle por nodo** permite elegir un nodo y revisar su MAC, capacidades declaradas, inventario asignado por ID lógico y sensor SQL, instrucción/ACK, RSSI, últimas mediciones y lecturas temporales de mantenimiento. Los pines físicos pertenecen al firmware del nodo y no se leen de la API. Los ajustes de red también aparecen ahí.

## Manifiesto, registro y solicitudes de lectura

Con `CONFIG_TECLA_GATEWAY_ESPNOW_NODES_ENABLE=y`, el gateway consulta `GET /api/gateway/v1/manifest` al iniciar su consumidor y cada 60 segundos cuando la conexión central está disponible. Valida el snapshot, lo guarda completo en NVS antes de usarlo y utiliza la lista explícita de ID técnico + MAC y el mapping de sensores. La copia local incluye hashes, estados, intervalos, sensor SQL, ranura y tipos SQL. Tras reiniciar, si existe una copia válida, puede identificar los nodos/sensores aunque la API esté fuera de línea; la copia puede quedar desactualizada. Una copia inválida hace que el gateway falle cerrado. No vincula nodos por RSSI ni por una MAC observada.

El gateway también consulta órdenes por status/lease/dispatch y las procesa por una FIFO NVS. La cola solo transmite cuando el servidor autoriza un intento reciente. La solicitud de lectura por radio se responde cuando un nodo vinculado despierta y anuncia que escucha: `SAMPLE_REQUEST` o `SAMPLE_SKIP`. El nodo confirma la instrucción y mide solo después de una solicitud válida. El gateway no despierta a un nodo dormido. La página separa instrucción, respuesta del nodo y lectura recibida. El callback de envío ESP-NOW es de capa MAC; el ACK de aplicación confirma la etapa real.

## Promedios, lecturas locales y límites

El promedio ambiental agrupa por nodo, ranura, medición y hashes del manifiesto. Solo usa sensores administrativos operativos y lecturas con salud `FUNCIONANDO`; aparece desde la primera muestra válida. `menuconfig` permite elegir la ventana (3–5 muestras), el mínimo para recortar y la caducidad (1–24 cadencias anunciadas por el nodo). Por defecto conserva cinco muestras, usa todas con menos de tres y desde tres excluye una mínima y una máxima. La tabla informa recibidas, usadas y excluidas. RSSI y valores de mantenimiento quedan fuera. No reemplaza ni borra las muestras originales y se pierde al reiniciar. El promedio no bloquea la recepción ni el envío crudo. V3 sigue desactivado por defecto.

El caché local de mantenimiento solo acepta una lectura cuando el nodo está operativo y el manifiesto exacto marca el sensor `EN MANTENIMIENTO`. Conserva hasta 16 valores individuales por cinco horas; al llenarse, quita la lectura capturada más antigua, admite la nueva y muestra el contador de retiradas. No usa NVS ni el API central. El ACK de radio confirma la copia temporal del frame en la FIFO raw de 64 tramas, no la persistencia después de reiniciar. El caché, los reportes locales, RSSI y promedio se borran al reiniciar.

El gateway sigue el canal del router al conectarse; el punto de acceso local y ESP-NOW comparten ese canal porque el equipo tiene una sola radio. Si pierde Wi‑Fi, conserva el servicio local en el canal de respaldo y reintenta con espera escalonada. Los nodos vinculados buscan el gateway por el rango permitido cuando no responde en su último canal y guardan el canal nuevo tras recibir una respuesta válida. Si el router cambia de canal dentro del rango configurado, no se necesita reprogramar los nodos; el teléfono conectado al punto de acceso local podría tener que reconectarse. El código de país y rango de búsqueda se seleccionan al compilar, y deben coincidir entre gateway y nodo. La ruta de radio está detrás de Kconfig y aún no hay build ESP-IDF ni verificación física en este checkout.

La pestaña **Conexión** consulta `/api/config/network` cada cinco segundos. Además del estado del router y del API, muestra `radio_channel`, leído directamente con `esp_wifi_get_channel()`, y `gateway_sta_mac`, leído con `esp_wifi_get_mac(WIFI_IF_STA)`; esta es la MAC que deben usar los nodos como destino ESP-NOW. El canal mostrado es el que la radio usa en ese momento para Wi‑Fi, SoftAP y ESP‑NOW; no es un canal guardado en la página. En AP+STA, el canal del router conectado tiene prioridad, por lo que el SoftAP y el teléfono pueden cambiar de canal al reconectar.

## Separación del servidor y la página

servidor_local.c contiene el servidor HTTP, las rutas y el estado en memoria. pagina_local.c conserva el HTML, CSS y JavaScript del panel, y pagina_local.h expone el recurso al manejador de ruta. Ambos fuentes están registrados en firmware/gateway/src/CMakeLists.txt.
