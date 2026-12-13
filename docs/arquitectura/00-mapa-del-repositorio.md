# Mapa del repositorio embebido

Guía para encontrar el código activo, seguir una lectura y distinguir firmware, pruebas aisladas y material de evidencia.

## Recorrido de una medición

1. El nodo arranca en [nodo/src/app/app_main.c](../../firmware/nodo/src/app/app_main.c) y carga identidad, perfil y configuración local.
2. La lectura y sus validaciones están en firmware/nodo/src/sensors/. El perfil de nodo 4 lee cuatro entradas SEN0193 por ADS1115 y reporta mV crudos para diagnóstico local; solo hace falta calibrar si se quiere convertir esos valores a porcentaje de humedad.
3. Si la opción de radio v3 está habilitada, [nodo/src/radio/node_wire_v3_espnow.c](../../firmware/nodo/src/radio/node_wire_v3_espnow.c) realiza rendezvous y maneja mensajes de aplicación. Sin v3, el nodo activo solo hace una lectura local y no transmite; no se debe asumir que una lectura llega al gateway.
4. El gateway arranca en [gateway/src/aplicacion/inicio_gateway.c](../../firmware/gateway/src/aplicacion/inicio_gateway.c). Su callback recibe tramas y delega envío serializado de radio a [gateway/src/radio/envio_espnow_gateway.c](../../firmware/gateway/src/radio/envio_espnow_gateway.c).
5. El dispatch y los puentes de telemetría validan y traducen el mensaje. La cola de lecturas, la cola de órdenes, el manifiesto y los diagnósticos tienen módulos propios bajo firmware/gateway/src/.
6. La página local se sirve por [web_server/servidor_local.c](../../firmware/gateway/src/red/servidor_web/servidor_local.c); su HTML, estilos y JavaScript están separados en [pagina_local.c](../../firmware/gateway/src/red/servidor_web/pagina_local.c). No es la web central.
7. La web central está en el repositorio CimaInvernadero: navegador → frontend → backend/API → base de datos. El gateway puede usar la API, pero la presencia de endpoints en web no prueba que el firmware esté conectado a ellos.

## Mapa de carpetas

| Ruta | Contenido y responsabilidad |
|---|---|
| Circuito/ | Proyectos de diseño eléctrico y documentación del circuito. |
| Pruebas/ | Ensayos y prototipos independientes. No forman parte del build de los targets actuales. |
| firmware/nodo/ | Proyecto ESP-IDF del nodo. Su configuración decide qué perfil, radio y políticas se compilan. |
| firmware/gateway/ | Proyecto ESP-IDF del gateway y sus componentes. |
| firmware/protocol/v3/ | Codificador/decodificador y dispatch del formato de trama ESP-NOW v3; es distinto del protocolo heredado v2. |
| firmware/comun/ | Código compartido; revisar su CMake antes de añadirlo a un target. |
| docs/arquitectura/ | Decisiones, estados, identidad y este mapa. |
| docs/protocolo/ | Contratos wire y compatibilidad. |
| docs/referencias/ | Fuentes técnicas y pendientes de confirmación. |
| docs/pruebas/ | Método y evidencias de validación. |
| docs/Talleres/ | Material de talleres y evidencia académica. Conservarlo. |
| work/ | Área local de respaldos. No es parte del firmware; conservar su contenido y no incluirlo en commits. |

## Límites entre módulos del gateway

- app/inicio_gateway.c conserva el flujo de arranque y la coordinación de servicios; aún es el archivo más grande y contiene lógica de integración API/telemetría que conviene extraer por etapas.
- radio/envio_espnow_gateway.c serializa envíos y espera el callback de la capa MAC; no decide si el nodo aplicó una instrucción.
- queue/ y commands/ manejan persistencia local y correlación de órdenes.
- registry/ persiste el registro y la copia válida del manifiesto.
- telemetry/ traduce y valida las estructuras de lectura y configuración.
- diagnostics/ mantiene RSSI, promedio y lecturas locales en RAM.
- network/web_server/servidor_local.c mantiene rutas HTTP, snapshots y configuración de la página local; [pagina_local.c](../../firmware/gateway/src/red/servidor_web/pagina_local.c) contiene solo el recurso visual.

## Cómo interpretar el estado

- “Incluido en CMake” significa que la fuente forma parte del target; no demuestra que compile en el entorno ESP-IDF disponible.
- “Prueba host aprobada” demuestra el módulo evaluado en PC, no el comportamiento eléctrico o de radio del ESP32.
- V2/v3 nombran formatos de trama ESP-NOW, no versiones de firmware. V3 está optativa; V2 se conserva como receptor heredado del gateway. Revise [el estado candidato](../../firmware/STATUS_CANDIDATO.md) antes de afirmar que el recorrido completo está probado.
- No mezcle archivos de work/, sdkconfig local, ajustes de IDE, Circuito/ o Pruebas/ con un commit de firmware sin revisar cada archivo.
