# Firmware del sistema de invernadero

Esta carpeta contiene los dos proyectos ESP-IDF del repositorio: nodo y gateway. Empiece por esta guía; para el estado real y sus límites, consulte [STATUS_CANDIDATO.md](STATUS_CANDIDATO.md) y el [mapa del repositorio](../docs/arquitectura/00-mapa-del-repositorio.md).

El inventario de directorios de compilación se mantiene en [BUILD_CATALOG.md](BUILD_CATALOG.md).

## Proyectos y entrada de compilación

| Proyecto | Entrada de aplicación | Configuración del target |
|---|---|---|
| Nodo | nodo/src/app/app_main.c | nodo/CMakeLists.txt y nodo/src/CMakeLists.txt |
| Gateway | gateway/src/aplicacion/inicio_gateway.c | gateway/CMakeLists.txt y gateway/src/CMakeLists.txt |

Los archivos incluidos en cada target se definen en sus CMakeLists. Los prototipos bajo la carpeta raíz Pruebas son proyectos separados; no se incorporan automáticamente al nodo ni al gateway. Las pruebas unitarias del nodo y protocolo permanecen junto al módulo que ejercitan; el índice está en Pruebas/README.md y los resultados físicos en Pruebas/Resultados/.

## Prueba física reciente

El 7 de diciembre se compiló y cargó en el nodo 4 una imagen de prueba con ADS1115/SEN0193, radio activa y ciclos de 30 s. El nodo leyó los cuatro canales, transmitió un porcentaje válido de A3 y recibió confirmación local del gateway. Los mV se quedaron en la consola del nodo. Esto no confirma el POST a la API ni valida DHT22, VEML7700 o porcentaje de batería. Consulte [resultado detallado](../Pruebas/Resultados/Nodo4_SEN0193_2026-12-07.md).

El target se elige aparte de las opciones TECLA: gateway C5 = `esp32c5`, nodo C3 SuperMini = `esp32c3` y nodo ESP32-WROOM = `esp32`. Para el gateway Waveshare C5 N16R8, **Serial flasher config > Flash size** debe quedar en 16 MB. El `sdkconfig` local de esta copia está en 16 MB y se ignora en Git; cada computadora debe generar su propia configuración.

## Formatos de radio: heredado y actual

Estos números identifican **formatos de mensajes TECLA transportados por ESP-NOW**, no versiones del firmware ni versiones del transporte de Espressif. Los formatos tienen bytes y campos diferentes; no se deben mezclar ni reinterpretar.

| Nombre | Significado | Código | Uso y estado |
|---|---|---|---|
| Protocolo TECLA sobre radio v2 (heredado) | Tramas C empaquetadas (`packed`) | `comun/protocolo/tecla_protocol.h`, `TECLA_VERSION_PROTOCOLO=2` | El gateway conserva el receptor compatible con equipos antiguos. No es el flujo de radio del nodo activo cuando v3 está deshabilitado. |
| Protocolo TECLA sobre radio v3 (candidato) | Tramas serializadas byte por byte | `protocol/v3/`, `TECLA_WIRE_V3_VERSION=3` | Ruta nueva de nodo y gateway, optativa en Kconfig y desactivada por defecto. Tiene pruebas host, pero falta build ESP-IDF y prueba física/extremo a extremo. |
| ESP-NOW de Espressif v1/v2 | Variantes del transporte ESP-NOW, incluidos límites de tamaño | Documentación de Espressif | No son las versiones del protocolo TECLA indicadas en las dos filas anteriores. |
| API v1 | Contrato HTTP/JSON entre gateway y servidor | Repositorio web, `docs/API_GATEWAY_V1.md` | Es independiente de la versión ESP-NOW. |
| Esquema NVS | Formato de datos guardados en cada dispositivo | Módulos `storage/` y `registry/` | Cada esquema tiene su propia versión; no se numera como la versión de radio. |

Estado al desactivar la opción v3: el nodo hace una lectura local y termina, **sin transmitir por v2 ni por v3**; el gateway conserva su receptor v2. Al activar v3, el nodo usa la ruta v3 y el gateway puede clasificar las tramas por su versión, manteniendo aparte el receptor v2. Esa compatibilidad de gateway no demuestra una instalación mixta probada.

En el nodo, `TECLA_NODO_ID` (1–4) solo conserva el identificador de tramas heredadas; no selecciona sensores ni representa la identidad técnica. Las capacidades se seleccionan por separado en `idf.py menuconfig`, en “Sensores conectados y pines”. Allí se activan sensores y se eligen GPIO, direcciones I²C y entradas ADS1115. El target de placa ESP-IDF se selecciona aparte. Para radio, `firmware_node_id` se provisiona en NVS; no se deriva del ID legacy, de la MAC ni de SQL.

## Ajustes de `menuconfig`

Abra `idf.py menuconfig` desde el proyecto y el directorio de build del equipo que vaya a preparar. Las opciones se encuentran en estos grupos:

| Proyecto | Grupo | Qué controla |
|---|---|---|
| Nodo | `Configuración y comunicación del nodo TECLA > Sensores conectados y pines` | Sensores habilitados, GPIO, bus I²C, dirección del VEML7700/ADS1115 y entradas analógicas. |
| Nodo | `Configuración y comunicación del nodo TECLA > Medición del divisor de batería` | Canal ADC1, resistencias y extremos aproximados de la batería. Confirmar el circuito físico antes de confiar en el porcentaje. |
| Nodo | `Configuración y comunicación del nodo TECLA > Comunicación del nodo` | Activa la radio y fija la MAC STA del gateway. La identidad técnica del nodo se provisiona aparte en NVS por USB/UART. |
| Nodo | `Configuración y comunicación del nodo TECLA > Wi-Fi y búsqueda del canal del gateway` | País, canal inicial preferido, rango que se recorrerá, tiempo total de búsqueda e intervalo entre avisos. El nodo recuerda en NVS el último canal con respuesta válida. |
| Nodo | `Configuración y comunicación del nodo TECLA > Reintentos, confirmaciones y sueño` | Reintentos de radio, tiempo de ACK, recuperación tras perder al gateway y sueño temporizado. |
| Gateway | `TECLA gateway > Wi-Fi y canales` | País, nombre del AP local, canal de respaldo cuando no hay router, timeout de conexión y esperas entre reintentos. El SSID y la contraseña del router se ingresan en la página local. |
| Gateway | `TECLA gateway > Servidor central` | ID registrado del gateway y URL inicial del API. La clave del API permanece en el archivo local privado. |
| Gateway | `TECLA gateway > Comunicación con nodos` | Habilita la ruta de radio TECLA actual. Debe coincidir con la opción de radio del nodo. |

El nodo recuerda en NVS el último canal en que recibió una respuesta válida del gateway. Al despertar prueba ese canal primero; si no existe o quedó fuera del rango elegido en `menuconfig`, usa el canal inicial preferido y recorre únicamente el rango configurado. En la página local del gateway, la pestaña **Conexión** muestra el canal real actual de la radio Wi-Fi/ESP-NOW y se actualiza cada cinco segundos. En modo AP+STA, el AP local comparte el canal del router; un teléfono puede necesitar reconectarse si ese canal cambia.

Cambiar el canal del router dentro del mismo país y del rango configurado no requiere recompilar los nodos. Cambiar el país o ampliar el rango sí requiere revisar y volver a compilar gateway y nodos. La MAC STA del gateway se introduce en el `menuconfig` de cada nodo y sigue siendo independiente del canal.

### Ajustes de instalación y seguridad

La MAC STA real del gateway se configura en `menuconfig` de cada nodo; las MAC de equipos heredados se mantienen en `*.local.h`. El ID del gateway va en `menuconfig`; la clave del API y la contraseña del punto de acceso local van en `gateway/src/configuracion/gateway_config.local.h`, excluido de Git. No suba secretos ni archivos `*.local.h` al repositorio. El ID técnico del nodo se provisiona en NVS por USB/UART. El SSID y la contraseña del router se ingresan en la página local y se guardan en NVS del gateway. El nodo informa su batería; el gateway decide la cadencia y el nodo guarda la última orden recibida en NVS.

## Mapa por responsabilidad

- nodo/: aplicación, selección independiente de sensores, lectura y validación, energía, identidad guardada en NVS, configuración y radio.
- gateway/src/aplicacion/: arranque y coordinación entre radio, colas, API, registro y página local.
- gateway/src/radio/: transporte ESP-NOW de bajo nivel. El resultado del callback MAC no es un ACK de aplicación.
- gateway/src/cola/ y gateway/src/comandos/: cola de órdenes y traducción entre orden de backend y mensaje de radio.
- gateway/src/registro/: asignaciones de nodos y copia local válida del manifiesto.
- gateway/src/telemetria/: traducción de mensajes de lectura y configuración de manifiesto.
- gateway/src/diagnosticos/: RSSI, promedios ambientales en RAM y lecturas locales de mantenimiento.
- gateway/src/red/: configuración de red y cliente URL; servidor_web/ contiene rutas y presentación de la página local.
- protocol/v3/: codec y dispatch de mensajes wire v3.
- comun/: piezas compartidas entre builds o verificables sin el ESP-IDF.

## Cómo se relacionan placa, nodo y sensores

**Placa → nodo: por la MAC.** Con `TECLA_NODE_ID_FROM_GATEWAY` el firmware no lleva número de nodo. Una placa sin ID usa uno provisional derivado de su MAC; el gateway busca esa MAC en el manifiesto (campo MAC del nodo en la web), le responde con el ID del nodo y la placa lo guarda en NVS. Para cambiar de placa basta con poner la nueva MAC en el nodo de la web. Al arrancar, el nodo imprime `PLACA: MAC …`; una MAC que no está en el manifiesto aparece en la web como detectada y en la página local del gateway en "Placas sin registrar".

**Lecturas → sensor: por el "ID en el firmware".** Cada sensor que se activa en `menuconfig` tiene un ID fijo. En la web, el campo "ID en el firmware" de cada sensor del nodo debe ser **exactamente** uno de estos (minúsculas, con guion):

| Sensor físico | ID en el firmware |
|---|---|
| DHT22 | `dht22-1` |
| VEML7700 | `veml7700-1` |
| SEN0193 en A0 / A1 / A2 / A3 del ADS1115 | `sen0193-1` / `sen0193-2` / `sen0193-3` / `sen0193-4` |

- No es un nombre libre: `dht-1`, `DHT-4`, `sen-5` o `legacy-4` no existen y el gateway **descarta** las lecturas de ese sensor. El nombre visible ("SEN 0", "Invernadero norte") va en "Nombre para mostrar".
- Puede repetirse en nodos distintos (cada nodo tiene su `dht22-1`), pero **no** dentro del mismo nodo.
- El gateway avisa en su log (`ID de firmware … no reconocido`) y en la ficha del nodo de la página local cuando un ID no coincide.

## Cómo configurar o ampliar sensores

Para añadir un sensor, revise las capas en este orden y mantenga cada identidad en su propio dominio:

1. **Hardware y lectura:** añada o confirme el driver en `nodo/src/sensors/` y documente sus límites y unidades. Un sensor sin driver activo no se debe anunciar como capacidad disponible.
2. **Selección de compilación:** active cada sensor disponible por separado en `nodo/src/Kconfig.projbuild`. Configure sus pines/direcciones en `menuconfig`. `sensor_capabilities.h` traduce esos interruptores en capacidades; no contiene combinaciones nombradas ni depende de `TECLA_NODO_ID`.
3. **Identidad de radio:** agregue el par exacto `sensor_firmware_id + canal` y un código de slot no usado en `gateway/src/telemetria/puente_telemetria.c`. Ese registro es la única traducción entre identidad legible y slot compacto; no cambie el significado de un código ya publicado.
4. **Mediciones:** agregue nombres, unidades y códigos compatibles con el catálogo en el mismo módulo y compruebe la traducción del manifiesto. El gateway obtiene los IDs SQL del manifiesto; no se deben fijar en el firmware.
5. **Pruebas y contrato:** amplíe `Pruebas/Pasarela/Telemetria/prueba_puente_telemetria.c`, `nodo/tests/sensor_selection_test.c` y `protocol/v3/` si cambian los bytes del mensaje. Coordine los cambios de API/web con el repositorio web.

Una asignación del servidor que el firmware no reconoce puede mostrarse en el inventario local, pero no tiene una traducción segura para subir lecturas. Debe agregarse driver, activar la capacidad y definir su slot antes de tratarla como medición central.

## Límites actuales de la organización

`gateway/src/aplicacion/inicio_gateway.c` todavía coordina muchas tareas y conserva parte del análisis JSON/HTTP; `gateway/src/red/servidor_web/servidor_local.c` reúne rutas y estado local. No conviene mover bloques por tamaño solamente. La siguiente separación segura es sacar el cliente de órdenes HTTP y el análisis del manifiesto a módulos con una interfaz explícita, manteniendo en `inicio_gateway.c` el arranque y el orden de tareas. Cada extracción debe tener una prueba host y luego una compilación ESP-IDF antes de reemplazar el flujo activo.

## Flujo de alto nivel

1. El nodo inicia, carga identidad y configuración, y consulta los sensores habilitados individualmente.
2. Cuando se habilita la ruta v3, el nodo espera su ventana de gestión, acepta instrucciones correlacionadas y transmite una lectura cuando el gateway la solicita. El ciclo de sueño depende de la configuración del target y de la política disponible.
3. El gateway recibe la trama, valida el formato y la asignación, y la coloca en la cola correspondiente.
4. El gateway muestra diagnósticos en su página local; según la ruta habilitada, también traduce y envía lecturas a la API web. La página local y la web central son superficies distintas.

La ruta de radio actual se habilita mediante opciones Kconfig y está desactivada en la configuración local por defecto; así, el nodo puede ejecutar lecturas locales sin transmitir. El gateway conserva compatibilidad con el formato de radio heredado. Los nombres internos `v2` y `v3` identifican esos formatos de trama, no versiones del firmware ni del producto. La página local tampoco demuestra que el ESP32 haya sido compilado o probado en hardware.

## Datos que se conservan

No retire ni mueva Circuito/, Pruebas/, docs/Talleres/ ni work/ durante una reorganización. Pueden contener evidencia, proyectos históricos, configuraciones locales o respaldos. Los archivos locales sin seguimiento se revisan uno por uno; no se incluyen con un git add general.
