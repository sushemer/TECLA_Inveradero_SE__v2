# Mapa del repositorio embebido

Guía para encontrar el código activo, seguir una lectura y distinguir firmware, pruebas aisladas y material de evidencia.

## Recorrido de una medición

1. El nodo arranca en [nodo/src/app/app_main.c](../../firmware/nodo/src/app/app_main.c) y carga identidad, perfil y configuración local.
2. La lectura y sus validaciones están en firmware/nodo/src/sensors/. El SEN0193 no se debe considerar activo si falta su driver ADS1115 y la calibración correspondiente.
3. Si la opción de radio v3 está habilitada, [nodo/src/radio/node_wire_v3_espnow.c](../../firmware/nodo/src/radio/node_wire_v3_espnow.c) realiza rendezvous y maneja mensajes de aplicación. Sin esa opción, no se debe asumir que la lectura llega al gateway.
4. El gateway arranca en [gateway/src/app/app_main.c](../../firmware/gateway/src/app/app_main.c). Su callback recibe tramas y delega envío serializado de radio a [gateway/src/radio/gateway_espnow_tx.c](../../firmware/gateway/src/radio/gateway_espnow_tx.c).
5. El dispatch y los puentes de telemetría validan y traducen el mensaje. La cola de lecturas, la cola de órdenes, el manifiesto y los diagnósticos tienen módulos propios bajo firmware/gateway/src/.
6. La página local se sirve por [web_server/local_server.c](../../firmware/gateway/src/network/web_server/local_server.c); su HTML, estilos y JavaScript están separados en [local_page.c](../../firmware/gateway/src/network/web_server/local_page.c). No es la web central.
7. La web central está en el repositorio CimaInvernadero: navegador → frontend → backend/API → base de datos. El gateway puede usar la API, pero la presencia de endpoints en web no prueba que el firmware esté conectado a ellos.

## Mapa de carpetas

| Ruta | Contenido y responsabilidad |
|---|---|
| Circuito/ | Proyectos de diseño eléctrico y documentación del circuito. |
| Pruebas/ | Ensayos y prototipos independientes. No forman parte del build de los targets actuales. |
| firmware/nodo/ | Proyecto ESP-IDF del nodo. Su configuración decide qué perfil, radio y políticas se compilan. |
| firmware/gateway/ | Proyecto ESP-IDF del gateway y sus componentes. |
| firmware/protocol/v3/ | Codificador/decodificador y dispatch del protocolo v3. |
| firmware/comun/ | Código compartido; revisar su CMake antes de añadirlo a un target. |
| docs/arquitectura/ | Decisiones, estados, identidad y este mapa. |
| docs/protocolo/ | Contratos wire y compatibilidad. |
| docs/referencias/ | Fuentes técnicas y pendientes de confirmación. |
| docs/pruebas/ | Método y evidencias de validación. |
| docs/Talleres/ | Material de talleres y evidencia académica. Conservarlo. |
| work/ | Área local de respaldos. No es parte del firmware; conservar su contenido y no incluirlo en commits. |

## Límites entre módulos del gateway

- app/app_main.c conserva el flujo de arranque y la coordinación de servicios; aún es el archivo más grande y contiene lógica de integración API/telemetría que conviene extraer por etapas.
- radio/gateway_espnow_tx.c serializa envíos y espera el callback de la capa MAC; no decide si el nodo aplicó una instrucción.
- queue/ y commands/ manejan persistencia local y correlación de órdenes.
- registry/ persiste el registro y la copia válida del manifiesto.
- telemetry/ traduce y valida las estructuras de lectura y configuración.
- diagnostics/ mantiene RSSI, promedio y lecturas locales en RAM.
- network/web_server/local_server.c mantiene rutas HTTP, snapshots y configuración de la página local; [local_page.c](../../firmware/gateway/src/network/web_server/local_page.c) contiene solo el recurso visual.

## Cómo interpretar el estado

- “Incluido en CMake” significa que la fuente forma parte del target; no demuestra que compile en el entorno ESP-IDF disponible.
- “Prueba host aprobada” demuestra el módulo evaluado en PC, no el comportamiento eléctrico o de radio del ESP32.
- La ruta v3 está controlada por configuración y es distinta de la ruta legacy. Revise firmware/STATUS_CANDIDATO.md para el estado actual antes de afirmar el recorrido completo.
- No mezcle archivos de work/, sdkconfig local, ajustes de IDE, Circuito/ o Pruebas/ con un commit de firmware sin revisar cada archivo.
