# Firmware del sistema de invernadero

Esta carpeta contiene los dos proyectos ESP-IDF del repositorio: nodo y gateway. Empiece por esta guía; para el estado real y sus límites, consulte [STATUS_CANDIDATO.md](STATUS_CANDIDATO.md) y el [mapa del repositorio](../docs/arquitectura/00-mapa-del-repositorio.md).

## Proyectos y entrada de compilación

| Proyecto | Entrada de aplicación | Configuración del target |
|---|---|---|
| Nodo | nodo/src/app/app_main.c | nodo/CMakeLists.txt y nodo/src/CMakeLists.txt |
| Gateway | gateway/src/app/app_main.c | gateway/CMakeLists.txt y gateway/src/CMakeLists.txt |

Los archivos incluidos en cada target se definen en sus CMakeLists. Los prototipos bajo la carpeta raíz Pruebas son proyectos separados; no se incorporan automáticamente al nodo ni al gateway.

## Mapa por responsabilidad

- nodo/: aplicación, perfiles de sensores, lectura y validación, energía, identidad guardada en NVS, configuración y radio.
- gateway/src/app/: arranque y coordinación entre radio, colas, API, registro y página local.
- gateway/src/radio/: transporte ESP-NOW de bajo nivel. El resultado del callback MAC no es un ACK de aplicación.
- gateway/src/queue/ y commands/: persistencia de órdenes y traducción entre orden de backend y mensaje de radio.
- gateway/src/registry/: asignaciones de nodos y copia local válida del manifiesto.
- gateway/src/telemetry/: traducción de mensajes de lectura y configuración de manifiesto.
- gateway/src/diagnostics/: RSSI, promedios ambientales en RAM y lecturas locales de mantenimiento.
- gateway/src/network/: configuración de red y cliente URL; web_server/ contiene rutas y presentación de la página local.
- protocol/v3/: codec y dispatch de mensajes wire v3.
- comun/: piezas compartidas entre builds o verificables sin el ESP-IDF.

## Flujo de alto nivel

1. El nodo inicia, carga identidad/perfil/configuración y consulta sus sensores configurados.
2. Cuando se habilita la ruta v3, el nodo espera su ventana de gestión, acepta instrucciones correlacionadas y transmite una lectura cuando el gateway la solicita. El ciclo de sueño depende de la configuración del target y de la política disponible.
3. El gateway recibe la trama, valida el formato y la asignación, y la coloca en la cola correspondiente.
4. El gateway muestra diagnósticos en su página local; según la ruta habilitada, también traduce y envía lecturas a la API web. La página local y la web central son superficies distintas.

La ruta v3 se habilita mediante opciones Kconfig y no debe confundirse con el comportamiento legacy predeterminado. La página local no demuestra que el ESP32 haya sido compilado ni probado en hardware.

## Datos que se conservan

No retire ni mueva Circuito/, Pruebas/, docs/Talleres/ ni work/ durante una reorganización. Pueden contener evidencia, proyectos históricos, configuraciones locales o respaldos. Los archivos locales sin seguimiento se revisan uno por uno; no se incluyen con un git add general.
