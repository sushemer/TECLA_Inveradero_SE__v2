# Interfaz local del gateway

La página `/` es un panel de diagnóstico local servido por el SoftAP WPA2. No es la web central y no requiere Internet para abrirse.

## Datos disponibles

| Ruta | Contenido |
|---|---|
| `/` | Nodos vinculados, MAC cuando está disponible, edad del último reporte, modo/salud/batería/intervalo reportados, mediciones del último paquete, RSSI, promedio local y ajustes de red. |
| `/api/nodes` | Fuente de la lista (manifiesto vigente, último manifiesto válido o respaldo compilado), ID técnico, MAC, inventario de sensores del manifiesto si se consultó, capacidades declaradas por el nodo, último reporte, etapa de instrucción y RSSI. Reportes/capacidades/RSSI son volátiles y se borran al reiniciar. |
| `/api/averages` | Media aritmética de las cinco muestras ambientales válidas más recientes por nodo/ranura/medición, dentro de cinco horas. Menos de cinco muestra el conteo y no publica una media. |
| `/api/config/network` | Lectura/actualización de Wi-Fi y URL base de la API; las claves no se devuelven en la lectura. |

Los datos del último reporte proceden de una trama procesada por la ruta local. RSSI es la potencia del paquete que recibió el gateway; no significa que el nodo siga conectado. La página no declara que el nodo esté “sin conexión” solo por la edad del último paquete.

## Registro de nodos y dirección del intercambio

Con v3 activado, el gateway consulta `GET /api/gateway/v1/manifest` al iniciar la tarea y cada 60 s mientras está conectado. La vinculación ID técnico + MAC se guarda como último registro válido en NVS y se usa como lista permitida de radio. La página identifica si usa manifiesto de API, copia local válida o configuración compilada de respaldo. Cuando el servidor no está disponible después de reiniciar, la copia NVS disponible contiene ID/MAC, no el inventario detallado de sensores ni estados. Después de obtener un manifiesto, la página muestra los sensores asignados y diferencia esa asignación de las capacidades que el nodo anuncia por radio; ninguna de las dos prueba el cableado físico.

Hay dos consultas distintas. La consulta de configuración es gateway → API para obtener el manifiesto. La solicitud de lectura por radio solo se envía cuando un nodo vinculado anuncia que está despierto y escuchando: el gateway responde `SAMPLE_REQUEST` o `SAMPLE_SKIP`; el nodo confirma esa instrucción con boot/seq y solo mide después de una solicitud válida. El gateway no puede despertar por radio a un nodo que está dormido. HEARTBEAT duplicado recibe la misma respuesta; secuencia vieja, ID o MAC no vinculados se rechazan. La página separa instrucción enviada, confirmación del nodo y lectura recibida. La asignación de sensor SQL se muestra como inventario API; el slot medido se compara con sensores activos conocidos para permitir el promedio local, pero no se traduce aún a `sensor_id` ni se envía v3 a la API central.

## Red local y límites

El servidor local se inicia antes de esperar la conexión STA. La configuración central se expresa como URL base común de API, mientras credenciales de acceso son propias de cada gateway. AP y ESP-NOW deben operar en el canal previsto; si el router fuerza un canal incompatible, el gateway pausa la conexión central para mantener la radio local.

El promedio conserva hasta cinco muestras recientes por serie, dentro de una ventana de cinco horas; menos de cinco muestra conteo pero no promedio. Las muestras se filtran por modo/estado de sensor y valores válidos. La FIFO raw v3 tiene capacidad de 64 frames RAM. Si se llena, el gateway NACKea la trama y la página indica que llegó pero no quedó en cola para envío central; aun así, una copia derivada puede actualizar el diagnóstico/promedio local. Aún no hay consumidor HTTP v3 que drene esa FIFO, persistencia central para v3, build ESP-IDF ni prueba en ESP32 confirmada. El comportamiento radio/página sigue detrás de Kconfig y requiere validación de hardware antes de considerarlo operativo.
