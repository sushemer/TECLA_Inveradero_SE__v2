# Identidad, enrolamiento y capacidades de firmware

**Estado:** mapa del código y el enrolamiento vigente. La selección independiente de sensores, identidad NVS, radio, manifiesto last-known-good, puente HTTP y consumidor de órdenes están implementados detrás de Kconfig; la configuración local de radio sigue apagada por defecto. La consola UART de identidad también es opcional. En esta actualización solo se revisaron documentos: no se hizo build ESP-IDF ni prueba física. La fuente del contrato central es `CimaInvernadero/docs/API_GATEWAY_V1.md`.

## Identidades que no deben mezclarse

| Identidad | Autoridad/ciclo | Uso |
|---|---|---|
| MAC de fábrica STA | ESP32/eFuse; leer con `esp_read_mac(..., ESP_MAC_WIFI_STA)` | Transporte ESP-NOW y asociación vigente. No autentica por sí sola y no identifica sensores. |
| `firmware_node_id` | Provisionamiento duradero; `uint32` positivo | ID técnico estable que viaja en wire v3 y API. No se deriva de MAC ni perfil. Si falta/se borra NVS, queda sin provisionar hasta pairing explícito. |
| `dispositivo.id` / `nodo_id` | Base de datos central | ID SQL de la entidad nodo. Solo lo conoce gateway/API; no se compila en nodo ni se envía por radio. |
| `sensor_id` | Base de datos central, instancia/historial | Gateway traduce el mapping del manifiesto; nunca viaja por ESP-NOW ni se quema en el binario. |
| `sensor_firmware_id` + `canal` | Registry/capability de firmware y manifiesto | Identifica la instancia física dentro de una capacidad compilada. Son strings API exactos (trim y luego match byte a byte); el API no exige minúsculas ni valida contra el registry. |
| Capacidades seleccionadas | Interruptores Kconfig por sensor y opciones de pines | Describe lo que puede medir ese build. No equivale a nodo físico, MAC, ID SQL, inventario asignado ni estado administrativo. |
| `command_config_revision` (`config_revision` alias legacy) | Estado de configuración/commands API | API v1 ahora reserva el contador monotónico uint32 a COMMAND_CONFIG. Asignación cambia `assignment_revision`; estado/cadencia/metadatos, `manifest_revision`. MANIFEST_ACK no confirma comandos. |

El camino heredado todavía usa `TECLA_ID_NODO` como ID del encabezado. El camino de radio nuevo usa `firmware_node_id` leído de NVS. La selección de sensores se hace de forma independiente en `idf.py menuconfig`; ninguno de esos valores es un ID SQL.

## Mapa del firmware activo

| Archivo | Estado actual | Cambio objetivo |
|---|---|---|
| `firmware/nodo/src/app/inicio_gateway.c` | Inicializa storage, puede iniciar REPL de identidad, exige identidad NVS válida y registra `UNPROVISIONED` si falta. En cada despertar intenta medir batería por ADC1. Con `CONFIG_TECLA_NODE_ESPNOW_ENABLE=y`, hace rendezvous, toma una muestra si el gateway lo solicita, envía batería en HEARTBEAT y espera ACK de aplicación. Con radio v3 y sueño temporizado habilitados, programa el próximo despertar según batería/configuración. Las opciones deben coincidir con la configuración del gateway y verificarse en la placa. | Confirmar provisioning/placa/UART, lectura real del canal ADC, rango de batería y temporización/consumo en hardware. |
| `firmware/comun/operacion/ciclo_nodo.*` | Máquina de estados pura host-testable incluida en el CMake activo. El adaptador ESP-NOW v3 la usa para conservar el frame y correlacionar ACKs/reintentos cuando v3 está habilitado. | El retry/rendezvous y el tratamiento local-only de sensores en mantenimiento están conectados en código; falta validar tiempos y recuperación con nodos/gateway reales. |
| `firmware/nodo/src/power/battery_adc_espidf.*` + `battery_estimator.*` | El camino activo lee el divisor por ADC1 al despertar, promedia 16 conversiones del mismo ciclo, reconstruye mV con R1/R2 y calcula porcentaje lineal aproximado. Defaults: 220 kΩ/100 kΩ, 2500–3650 mV y canales GPIO0/ADC1_CH0 en C3, GPIO34/ADC1_CH6 en ESP32 clásico. No guarda lecturas en NVS. | Confirmar pin real del punto medio, comparar mV con multímetro y ajustar límites a la batería instalada; el porcentaje no es un estado de carga calibrado. |
| `firmware/comun/operacion/battery_cadence.*` + `firmware/nodo/src/power/wake_schedule.*` | Nodo y gateway comparten una sola regla: >50% 10 min; >25–50% 20 min; >10–25% 40 min; <=10% 60 min. En operativo eleva la cadencia de muestreo/gestión sin acortar intervalos mayores configurados; en inactivo/mantenimiento omite muestras ambientales y solo agenda el próximo reporte de gestión/batería. Si la batería es inválida, conserva cadencias configuradas. | Confirmar comportamiento, estabilidad de porcentaje y consumo por intervalos en las cuatro placas; no hay histéresis ni apagado por batería baja. |
| `firmware/nodo/src/configuracion/configuracion_sensores.h` | Combina los interruptores independientes de sensor y GPIO/direcciones configurados; IDs locales 1..6 quedan para lectura heredada. La radio nueva usa códigos estables `0x01`, `0x02` y `0x10..0x13`. | La correspondencia de slots wire está implementada; falta verificar el mapa físico de cada entrada en placa. |
| `firmware/nodo/src/sensors/lectura_sensores.c` | DHT22, VEML7700 y cuatro canales ADS1115/SEN0193 se compilan según interruptores Kconfig separados; ADS1115 informa mV diagnósticos. | Confirmar cableado, dirección y niveles en placa. Calibrar suelo seco/húmedo solo si se desea calcular porcentaje. |
| `firmware/nodo/src/storage/configuracion_nvs.c/.h` | Guarda configuración remota. Init ya no borra NVS automáticamente al hallar partición sin páginas/versión incompatible; propaga error para recuperación de servicio explícita. | Evitar borrado destructivo; procedimiento físico de recuperación todavía pendiente. |
| `firmware/nodo/src/storage/node_identity.c/.h` | Módulo host-testable: registro de 13 bytes `TNID`, schema 1, firmware ID uint32 LE y CRC-32/IEEE; carga, set-once y reprovision con flag de confirmación. CRC detecta corrupción, no autentica identidad; el flag no prueba una acción física. | Conectar set-once/reprovision a CLI/ceremonia autorizada y definir recuperación contra registro central. Llamar operaciones desde una sola tarea, pues el helper genérico no serializa llamadas concurrentes. |
| `firmware/nodo/src/storage/node_identity_nvs.c/.h` | Adaptador NVS en namespace `tecla_identity`, clave `node_id_v1`; ID ausente/corrupto no se sustituye por MAC, sensor o SQL. | Habilitar la consola UART opcional para escribir la identidad durante commissioning. |
| `firmware/nodo/src/storage/node_identity_cli.c/.h` | Parser/procesador puro; se enlaza solo con la opción Kconfig activa y harness host pasa. Soporta `status`, `provision <id>`, `reprovision <id>`, confirmación exacta y `cancel`; estado pendiente en RAM. | Validar target IDF y consola física autorizada; el feature se mantiene opt-in. |
| `firmware/nodo/src/storage/node_identity_console.c/.h` + `Kconfig.projbuild` | Adaptador REPL UART opcional, llamado por `app_main` antes de comprobar identidad; Kconfig está desactivado por defecto y depende de `ESP_CONSOLE_UART`. Usa UART/baud configurados por ESP-IDF. | Sin build ESP-IDF ni prueba física; confirmar que bridge/board expone UART configurado y reservar acceso durante commissioning. |
| `firmware/nodo/CMakeLists.txt` | `TECLA_NODO_ID` conserva un ID de encabezado heredado; no selecciona sensores. | Elegir el target ESP-IDF por placa y cada sensor en menuconfig. |
| `firmware/nodo/src/CMakeLists.txt` | Pasa `TECLA_ID_NODO` solo al camino heredado; las capacidades proceden de Kconfig. | No volver a inferir sensores a partir del ID de nodo. |
| `firmware/gateway/src/aplicacion/inicio_gateway.c` | Mantiene la ruta heredada con peers estáticos 2/4. Con la opción de radio actual habilitada, consulta manifiesto, valida asignaciones, guarda la copia compacta last-known-good en NVS, actualiza la página local y conecta telemetría y comandos HTTP/radio. La configuración local mantiene la opción apagada. | Validar el flujo con build ESP-IDF, API temporal y placas reales; revisar el límite de almacenamiento NVS y recuperación sin Internet. URL vacía mantiene el gateway en modo local. |
| `firmware/gateway/src/Kconfig.projbuild` + `src/configuracion/configuracion_gateway.ejemplo.h` | URL base configurable por Kconfig/header local; vacía por defecto. La ruta actual construye endpoints API v1 para manifiesto, telemetría y comandos; la ruta heredada conserva `/lecturas`. | Provisionar URL, ID y clave por gateway. Validar HTTPS/certificado, transporte HTTP y respuesta de la API en la placa. |
| `firmware/gateway/src/cola/cola_comandos.*` | La FIFO durable NVS está conectada en código al consumidor HTTP status→lease→dispatch y a radio/ACK; conserva resultados hasta confirmación backend. | Probar persistencia y recuperación reales, expiración, lista de espera y reintentos con API temporal y nodos. |
| `firmware/protocol/v3/tecla_wire_v3.*` | Codec bytewise y adaptadores de radio actuales están conectados en los proyectos activos, pero se habilitan por Kconfig; las configuraciones locales mantienen la radio apagada. `v3` es el identificador técnico del formato, no una versión del firmware. | Validar en ESP-IDF y placas; faltan pruebas de radio/API integradas y protección CCMP. |

No se debe editar la variante `*-DESKTOP-BS27THB*` para cambiar el firmware activo. `TECLA_NODO_ID` permanece solo para el sendero heredado hasta una migración explícita.

## Protocolo de provisioning serial

Al habilitar `CONFIG_TECLA_NODE_IDENTITY_CONSOLE` en menuconfig, usar el puerto/baud de la consola UART que configure ESP-IDF (la configuración actual del proyecto apunta a UART0/115200, pero debe confirmarse en la placa). El REPL recibe `identity <acción>`: `identity status`; `identity provision <uint32>`; `identity reprovision <uint32>`; `identity confirm-reprovision <mismo uint32>`; `identity cancel`. El módulo host puro procesa la acción sin el prefijo `identity`. Se aceptan espacios/tabuladores repetidos y CR/LF alrededor, solo dígitos decimales ASCII, sin signo ni argumentos extra; línea máxima 48 bytes. `0` se rechaza y `UINT32_MAX` (4294967295) es válido como ID técnico positivo.

`provision` solo escribe si la identidad está ausente; repetir el mismo ID responde `ALREADY_PROVISIONED` sin escribir y proponer otro ID responde `ID_CONFLICT` sin sobrescribir. `reprovision` exige identidad válida, solo arma una solicitud en RAM y no escribe; la confirmación separada debe repetir exactamente el ID. `cancel` borra el estado pendiente; reset también lo borra. El adaptador responde `OK firmware_node_id=<id>\r\n` para status/provision/confirm exitosos, `CONFIRM firmware_node_id=<id>; use identity confirm-reprovision <id> or identity cancel\r\n` al armar reprovisión, `OK CANCELLED\r\n` al cancelar y `ERR <RESULT_NAME>\r\n` ante otros resultados. El comando no constituye autenticación: debe habilitarse solo durante acceso físico autorizado y deshabilitarse en builds desplegados. No hay credenciales en consola. Reprovision no se dispara automáticamente ni por macro. El app debe reiniciarse manualmente después de provisionar para salir del estado UNPROVISIONED. Nunca se debe interpretar un macro de perfil, MAC o SQL como ID provisionado.

## Procedimiento de incorporación

1. **Build:** elegir el target de placa y activar cada sensor por separado en menuconfig. Las capacidades resultantes no eligen `firmware_node_id`, `nodo_id`, MAC, sensor SQL ni ubicación.
2. **Provisionar identidad física:** leer MAC STA real del ESP32; el operador asigna/recupera un `firmware_node_id` positivo por un mecanismo local explícito (primera versión: USB/serial con acción del operador). El valor se persiste en NVS antes de habilitar la comunicación de radio actual. No usar ID de perfil o de SQL como sustituto.
3. **Nodo sin identidad:** NVS ausente, borrado o inválido deja al nodo en UNPAIRED; no genera un ID, no usa MAC como identity fallback, no acepta configuración radio y no publica telemetría central. El operador debe volver a provisionar explícitamente. La asociación posterior no puede suponerse por escuchar una trama.
4. **Candidato de gateway:** el firmware tiene código para reportar observaciones de `(firmware_node_id, MAC, boot, formato de radio/firmware, capabilities)` a `POST /api/gateway/v1/discovery/candidates`; la API no asigna. La administración permite revisarlas y vincular explícitamente gateway + nodo SQL + firmware ID. La transmisión requiere configuración y validación integrada; RSSI no define ownership ni se envía centralmente.
5. **Asignación autorizada:** el operador confirma en la UI. API ya tiene rutas `PUT .../nodes` para `nodo_id + firmware_node_id + mac_address` y `PUT .../sensors` para `sensor_id + sensor_firmware_id + canal`. El backend conserva historial y produce manifiesto scoped al gateway. Conflictos MAC/ID vigentes deben impedir asignación duplicada.
6. **Gateway:** cliente autenticado descarga manifiesto, verifica schema/hash/scope/estado, guarda snapshot íntegro como last-known-good en NVS y asocia cada `(MAC, firmware_node_id)` a capabilities. Una MAC desconocida permanece candidata; jamás se adopta por RSSI. Config/comando se envía unicast únicamente al mapping vigente, nunca broadcast.
7. **Sin Internet:** gateway puede seguir usando su último manifiesto íntegro para mostrar telemetría/mapping local. Sin API no obtiene status/lease/dispatch nuevos y por tanto no despacha comandos nuevos. No debe dejar configuraciones de manifiesto divergentes en FIFO. Al reconectar, primero GET manifiesto/presencia y compara hashes; si mapping cambió, datos viejos quedan con revisiones originales y no se remapean al snapshot nuevo.
8. **Revocación/reemplazo:** nueva asignación cierra historial previo. Cambio MAC o reemplazo de sensor produce nueva asociación SQL; gateway traduce con `assignment_revision`/`manifest_revision`. El firmware incluye las capacidades activadas en su build; SQL IDs y estados de inventario vienen en manifiesto. Si driver/capability física no existe en ese binario, el alta no puede inventarla: requiere habilitarla y generar un nuevo build.

MAC identifica transporte y sirve para match de peer; no es autenticación. La ruta actual de radio está implementada en código, pero aún no se ha validado su interoperabilidad en placa. CCMP tampoco está activado. API auth/HTTPS protege gateway-servidor, pero no resuelve suplantación/replay por radio; tratar el prototipo como entorno controlado.

## Configuración física de sensores

El proyecto mantiene un solo árbol de fuentes. La selección por placa y sensor se hace en `idf.py menuconfig` → **Configuración y comunicación del nodo TECLA** → **Sensores conectados y pines**. Los tres interruptores son independientes: DHT22, VEML7700 y SEN0193 mediante ADS1115. La configuración del divisor se encuentra en la sección de batería.

| Placa/función | Valor inicial | Ajustable en menuconfig |
|---|---|---|
| ESP32-C3, DHT22 | DATA GPIO4 | GPIO de datos DHT22 |
| ESP32-C3, I²C | SDA GPIO5, SCL GPIO6 | GPIO SDA/SCL |
| ESP32-C3, divisor batería | GPIO0 / ADC1_CH0 | Canal ADC1 conectado al punto medio |
| ESP32-WROOM, DHT22 | DATA GPIO4 | GPIO de datos DHT22; no usar GPIO34–39 porque son solo entrada |
| ESP32-WROOM, I²C | SDA GPIO21, SCL GPIO22 | GPIO SDA/SCL; evitar GPIO6–11, reservados para flash |
| ESP32-WROOM, divisor batería | GPIO34 / ADC1_CH6 | Canal ADC1 conectado al punto medio |
| VEML7700 | Dirección `0x10`, integración 100 ms | Dirección I²C |
| ADS1115 | Dirección `0x48`; SEN0193 1–4 a A0–A3 | Dirección y canal A0–A3 de cada entrada; los cuatro canales deben ser distintos |

Para el nodo que tiene ESP32-C3 + DHT22 + VEML7700 + divisor, selecciona target `esp32c3`, activa DHT22 y VEML7700, deja SEN0193 desactivado, revisa GPIO4/5/6, y confirma GPIO0/ADC1_CH0 para el punto medio del divisor. El cambio de sensores modifica las capacidades compiladas, pero no los IDs SQL ni el ID técnico almacenado en NVS. El ADS1115 reporta mV diagnósticos; no se infiere humedad del suelo sin calibración.

Una configuración de compilación separada por nodo puede guardarse en su propio directorio externo `-B`; no se crean proyectos o copias de fuente diferentes para cada combinación. Antes de radio, la identidad técnica se provisiona aparte por USB/serial. El build local de sensores puede dejar la radio desactivada para imprimir una lectura y terminar.

## Interoperabilidad fuera del checkout embebido

- **API y web:** el contrato, descubrimiento no vinculante, asignaciones, manifiesto y ciclo HTTP de comandos existen en el repositorio CimaInvernadero. Hay que configurar un entorno temporal y comprobar la integración real; una asignación web no demuestra que el hardware la haya aplicado.
- **Provisioning:** cada nodo necesita identidad técnica durable y MAC verificada; cada gateway su ID SQL, URL y clave propia. La configuración física se incorpora por build/provisioning local, no por la página central.
- **Seguridad de radio:** MAC filtra peers conocidos, pero no autentica. CCMP/claves por peer y protección de replay quedan para una fase posterior; no tratar el prototipo como radio autenticada.

## Pendientes de validación

1. Compilar los proyectos activos con ESP-IDF 5.5.2 y las opciones independientes de sensores elegidas para cada placa.
2. Provisionar por USB las identidades de los nodos, verificar las MAC físicas y configurar URL/ID/clave del gateway sin dejar secretos en archivos versionados.
3. Probar con API temporal el enrolamiento, GET del manifiesto, telemetría cruda, reintentos/deduplicación y ciclo de órdenes; conservar separados los registros de prueba.
4. Verificar en las placas radio ESP-NOW, cambio de canal, ventanas de escucha, ACK, pérdida de gateway/Internet y recuperación tras reinicio.
5. Medir consumo, ADC de batería y sensores con el cableado real. El porcentaje estimado y las cadencias deben ajustarse con esos datos.
6. CCMP y pruebas de seguridad radio quedan fuera del prototipo actual; la MAC por sí sola no autentica.
