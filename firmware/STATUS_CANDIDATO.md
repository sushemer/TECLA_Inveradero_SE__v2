# Estado del candidato de firmware (2026-11-30)

Este directorio contiene una base de firmware y módulos host-testables, no un firmware verificado físicamente. En esta revisión no se compila ESP-IDF ni se flashea. OTA queda fuera del alcance.

## Árbol activo y perfiles

Los proyectos ESP-IDF activos son `nodo/` y `gateway/`; comparten `protocol/v3/` y `comun/operacion/`. No hay un proyecto CMake activo bajo `Pruebas/`: sus árboles son prototipos históricos/aislados y no se deben confundir con el target `firmware/`.

`nodo/CMakeLists.txt` selecciona el ID de hardware heredado con `TECLA_NODO_ID=2|4` y deriva un perfil de sensor predeterminado (`DHT22_VEML7700` o `SEN0193_4CH_DECLARED`). `TECLA_SENSOR_PROFILE` se puede seleccionar explícitamente. El componente activo en `nodo/src/CMakeLists.txt` compila un solo `app_main.c` y un solo lector; las variantes cuyo nombre incluye `DESKTOP-BS27THB` no son referencias de CMake ni deben sumarse al target. Se conservan como archivos locales sin seguimiento.

`firmware_node_id` es identidad técnica independiente, cargada de NVS y requerida para iniciar el nodo. No se deriva del ID de perfil `TECLA_NODO_ID`, de una MAC STA ni de un ID SQL. Las MAC STA son identidades de transporte/allowlist configuradas localmente; no se fijan MAC de placas en este candidato.

## Configuración local encontrada (30 nov 2026)

En este checkout no existen `gateway/src/config/gateway_config.local.h` ni `nodo/src/configuracion/node_config.local.h`. Los ejemplos dejan SQL ID y clave de API vacíos, lista v3 estática en cero y MAC del gateway en cero. Los `sdkconfig` locales existen, pero `CONFIG_TECLA_GATEWAY_WIRE_V3_RADIO` y `CONFIG_TECLA_NODE_WIRE_V3_RADIO` están desactivados. Por tanto, la comunicación v3 descrita abajo no queda activa con la configuración actual: antes de compilar/flashear hacen falta identidades provisionadas, MAC real del gateway/nodos, canal coincidente, asignaciones y credenciales del gateway. El vínculo se crea explícitamente en la web/API. Con v3, el gateway carga el manifiesto completo validado desde API y conserva el último snapshot completo en NVS; la lista antigua ID/MAC no contiene mapping de sensores y no sustituye un manifiesto v3 válido.

Perfiles previstos (selección, sin build en esta revisión):

| Hardware | Target ESP-IDF | Perfil de sensor | Estado de sensor |
|---|---|---|---|
| Nodo 2 | ESP32-C3 | DHT22 + VEML7700 | Driver presente; lectura activa |
| Nodo 4 | ESP32-WROOM | Perfil SEN0193 x4 previsto, anuncia cero capacidades | Sin driver ADS1115 activo; no habilita ni reporta lecturas de suelo |

## Recorrido y estado comprobable

| Área | Implementado en código | Host-tested | Documentado | Hardware-tested | Pendiente |
|---|---|---|---|---|---|
| Wire v3 | Codificación/decodificación bytewise, validación de payload y tamaños | Pasó `wire_v3_test` (GCC) | `protocol/v3/` | No | Compatibilidad con nodos y gateway reales |
| Identidad del nodo | Carga desde NVS; modo seguro sin ID; consola opcional de provisioning | No ejecutado en esta revisión | `nodo/src/storage/` | No | Provisionar y recuperar ID en placa |
| Muestreo | Una lectura DHT22 por llamada; VEML7700 integración 100 ms y espera 120 ms | No prueba física; política host sí pasó | `nodo/src/sensors/MEASUREMENT_POLICY.md` | No | Ciclo periódico; verificar drivers y tiempos en hardware |
| Ciclo del nodo | Con v3 habilitado, `app_main.c` recupera identidad/configuración, abre rendezvous con el gateway, mide una vez solo si recibe solicitud, envía el frame y, si deep sleep está habilitado, programa el próximo despertar. Sin v3, hace una lectura local y retorna. | `ciclo_nodo_test`, `wake_schedule_test` y `radio_dispatch_test` pasaron en host | `nodo/src/app/app_main.c`, `nodo/src/power/` | No | ESP-NOW y deep sleep están apagados por defecto; porcentaje de batería no se mide ni interviene; comprobar ciclo, tiempos y recuperación en placa |
| Radio/ACK v3 | Nodo y gateway esperan el callback de envío antes de comenzar otra trama; timeout de 500 ms bloquea nuevos envíos hasta callback tardío o reinicio. Callback solo confirma capa MAC; el ACK de aplicación es separado. | `radio_dispatch_test` y `espnow_tx_gate_test` pasaron en host | `protocol/v3/`, `comun/operacion/espnow_tx_gate.c` | No | El adaptador FreeRTOS/ESP-IDF y ambas firmas de callback requieren build IDF; CCMP, interoperabilidad y pérdida de paquetes requieren placa |
| Descubrimiento gateway→API | Un `CAPABILITIES` no vinculado se convierte en candidato y se reporta autenticado al endpoint de observaciones; no vincula ni acepta órdenes/lecturas | El JSON del candidato pasó test host GCC estricto; transporte HTTP no probado | `gateway/src/discovery/README.md`, `gateway/src/app/app_main.c` | No | Probar con API temporal; la cola es RAM de 8 candidatos y requiere ID/clave/API configurados |
| Adquisición de MAC | Gateway imprime su MAC STA; el nodo la imprime después de iniciar ESP-NOW v3 | Revisión de código | `nodo/src/app/app_main.c`, `gateway/src/app/app_main.c`, headers `*.example.h` | No | La configuración local actual tiene v3 desactivado; habilitarlo para leer la MAC del nodo, registrar MACs físicas y definir CCMP |
| ACK del gateway | Scope 1 significa buffer local volátil; scope 3 deniega por caché llena. El helper espera callback MAC antes de permitir el siguiente envío; esto no demuestra entrega ni aplicación en el nodo | Pasó `radio_dispatch_test` y `espnow_tx_gate_test` en host | `protocol/v3/gateway_dispatch.c`, `comun/operacion/espnow_tx_gate.c` | No | No confundir callback MAC con commit en NVS, API o ACK de aplicación |
| Cola de telemetría | V2 conserva FIFO de 8 en RAM; v3 opcional asigna slots con el manifiesto, publica lecturas crudas en `/lecturas` y retira la cabeza tras respuesta completa por elemento | `telemetry_bridge_test` y `reading_average_test` pasaron en GCC host; no prueban el cliente HTTP/ESP-IDF | `gateway/src/telemetry/`, `gateway/src/app/app_main.c`, `API_GATEWAY_V1.md` | No | La FIFO v3 de 64 frames es volátil; una cabeza sin mapping o una caída de red bloquea las siguientes. Probar transporte/API en hardware |
| Cola de comandos | Con v3 habilitado, consumidor consulta estado/lease/dispatch, persiste orden en FIFO NVS, transmite un intento por lease, correlaciona ACK de aplicación y reporta resultado; conserva UNKNOWN/deadletter según contrato | Pruebas host del módulo NVS reportadas por separado; no prueban cliente HTTP, radio o NVS real | `gateway/src/queue/`, `gateway/src/app/app_main.c` | No | Integración HTTP/API y ACK físico; reloj/lease, reinicio, capacidad de deadletter y operación requieren prueba de campo |
| RSSI/página local | Página y endpoints locales muestran registro, capacidades, último reporte, gestión/ACK, RSSI, promedio, caché de mantenimiento y red | JavaScript y sintaxis C con stubs externos pasaron; no ejecutada en ESP32 | `gateway/src/network/web_server/README.md`, `gateway/src/diagnostics/` | No | Verificar SoftAP/canal, navegación y radio en placa; inventario persistido puede quedar viejo sin API |
| Promedio ambiental | Ventana RAM v3 de 5 h; conserva hasta 5 muestras válidas recientes por serie y promedia solo con 5; dedupe por boot/seq | `reading_average_test` host pasó en pruebas previas; este bloque no cambia su algoritmo | `gateway/src/diagnostics/READING_AVERAGE_SPEC.md` | No | Medir memoria/tiempos y recibir frames reales; RSSI, mantenimiento e inválidos quedan fuera |
| Lecturas de mantenimiento | Caché RAM local, manifiesto exacto, solo nodo operativo + sensor EN MANTENIMIENTO; máx. 16 lecturas/5 h, sin promedio ni POST central | `telemetry_cache_test`: routing, manifiesto obsoleto, dedupe/conflicto, TTL/capacidad y pérdida tras reinicializar caché, PASS en host | `gateway/src/diagnostics/TELEMETRY_CACHE_SPEC.md`, `gateway/src/network/web_server/local_server.c` | No | Overflow y consumo de RAM, recepción y presentación requieren placa |
| Batería/sueño | Política pura de intervalo por porcentaje y cálculo de siguiente despertar; `app_main.c` entra a deep sleep temporizado solo con Kconfig v3+sueño habilitados. El porcentaje no se mide y se pasa como no disponible, por lo que no cambia el intervalo | Pasaron `policy_test` y `wake_schedule_test` con entradas sintéticas | `nodo/src/power/`, `nodo/src/app/app_main.c`, `nodo/src/sensors/MEASUREMENT_POLICY.md` | No | ADC, circuito, química/calibración y medición bajo carga; no se aplica la política 10/20/40/60 min por batería todavía |

## CMake y pruebas

Los únicos CMake de firmware ESP-IDF activos están en `nodo/CMakeLists.txt`, `nodo/src/CMakeLists.txt`, `gateway/CMakeLists.txt` y `gateway/src/CMakeLists.txt`. No se ha validado su configuración con ESP-IDF en este candidato. Los archivos `*-DESKTOP-BS27THB.*` son locales y no aparecen en las listas `SRCS` activas.

Pruebas host ejecutadas (PowerShell; GCC ya instalado, sin descargar dependencias ni usar ESP-IDF). Este bloque reproduce las verificaciones relevantes y detiene el proceso si falla una compilación o ejecución:

```powershell
$repo = 'C:\Users\SUSHEMER\OneDrive\Documentos\GitHub\TECLA\INVERNADERO\TECLA_Inveradero_SE__v2'
$out = Join-Path $env:TEMP 'tecla-firmware-host-tests'
New-Item -ItemType Directory -Force $out | Out-Null
function Build-And-Run([string]$name, [string[]]$sources, [string[]]$includes, [string[]]$defines = @()) {
  $compilerArgs = @('-std=c11', '-Wall', '-Wextra', '-Werror')
  foreach ($include in $includes) { $compilerArgs += @('-I', $include) }
  foreach ($define in $defines) { $compilerArgs += "-D$define" }
  $exe = Join-Path $out "$name.exe"
  $compilerArgs += $sources + @('-lm', '-o', $exe)
  & gcc @compilerArgs
  if ($LASTEXITCODE -ne 0) { throw "compile failed: $name" }
  & $exe
  if ($LASTEXITCODE -ne 0) { throw "test failed: $name" }
}
Build-And-Run 'wire_v3_test' @("$repo\firmware\protocol\v3\tests\wire_v3_test.c", "$repo\firmware\protocol\v3\tecla_wire_v3.c") @("$repo\firmware\protocol\v3")
Build-And-Run 'radio_dispatch_test' @("$repo\firmware\protocol\v3\tests\radio_dispatch_test.c", "$repo\firmware\protocol\v3\gateway_dispatch.c", "$repo\firmware\protocol\v3\tecla_wire_v3.c", "$repo\firmware\comun\operacion\ciclo_nodo.c") @("$repo\firmware\protocol\v3", "$repo\firmware\comun\operacion")
Build-And-Run 'policy_test' @("$repo\firmware\nodo\tests\policy_test.c", "$repo\firmware\nodo\src\power\battery_policy.c", "$repo\firmware\nodo\src\sensors\sensor_validation.c") @("$repo\firmware\comun\protocolo", "$repo\firmware\nodo\src\power", "$repo\firmware\nodo\src\sensors")
Build-And-Run 'reading_average_test' @("$repo\firmware\gateway\tests\reading_average_test.c", "$repo\firmware\gateway\src\diagnostics\reading_average.c", "$repo\firmware\protocol\v3\tecla_wire_v3.c") @("$repo\firmware\protocol\v3")
Build-And-Run 'discovery_candidate_test' @("$repo\firmware\gateway\tests\discovery_candidate_test.c", "$repo\firmware\gateway\src\discovery\discovery_candidate.c") @("$repo\firmware\protocol\v3", "$repo\firmware\gateway\src\discovery")
foreach ($id in @(1, 2, 4)) { Build-And-Run "profile_matrix_$id" @("$repo\firmware\nodo\tests\profile_matrix_test.c") @() @("TECLA_SENSOR_PROFILE_ID=$id") }
```

El 30-11-2026 se recompilaron con GCC C11 `-Wall -Wextra -Werror` y pasaron 15 pruebas host: `wire_v3_test`, `radio_dispatch_test`, `ciclo_nodo_test`, `policy_test`, `node_identity_test`, `node_identity_cli_test`, `gateway_api_url_test`, `gateway_registry_test`, `rssi_monitor_test`, `telemetry_cache_test`, `reading_average_test`, `discovery_candidate_test` y la matriz de perfiles 1/2/4. Se cargaron las DLL de prueba en PowerShell x86; no se lanzaron `.exe`, para evitar el Asistente de compatibilidad de Windows. La prueba de promedios ahora usa tiempos coherentes y recorre siete muestras por serie para verificar que conserva las cinco más recientes; el cambio fue solo al fixture, no al algoritmo productivo. El `node --check` de la página local también pasó. Salidas host externas: `C:\Users\SUSHEMER\Documents\CodexBuilds\Invernadero\host-suite-dll-20261130`. La simulación Python previa reportada por otro turno no ejecuta el firmware C. Ninguna prueba host demuestra ESP-IDF, radio, transporte HTTP, API real ni hardware.

En este bloque, `telemetry_cache_test` se compiló con GCC C11 estricto y ejecutó como DLL desde PowerShell x86; PASS en manifiesto exacto, filtrado administrativo, duplicados/conflictos, capacidad, expiración, revisión obsoleta y pérdida al reiniciar. `local_server.c` pasó sintaxis host con stubs externos de ESP-IDF (se suprimió solo `-Wformat` por diferencias de printf entre MSVCRT y newlib), y el JavaScript extraído de esa fuente pasó `node --check`. Esto no prueba el servidor HTTP en ESP-IDF ni su ejecución en placa.

En la integración de telemetría se volvieron a compilar con GCC C11 `-Wall -Wextra -Werror` y a ejecutar en PowerShell x86 las pruebas actuales `telemetry_bridge_test` y `reading_average_test`; ambas pasaron. La primera comprueba traducción del manifiesto/slot a IDs SQL, unidades, hashes, valores inválidos, límites, outcomes incompletos y JSON de API; la segunda comprueba las cinco muestras válidas más recientes, ventana, duplicados y reinicio. Son pruebas de los módulos C host, no del task HTTP dentro de ESP-IDF.

Actualización de esta revisión: `espnow_tx_gate_test` (16.ª prueba host) se compiló con GCC C11 estricto como DLL y se ejecutó desde PowerShell x86 (sin lanzar el `.exe`); pasó exclusión de envíos simultáneos, resultado MAC, timeout con callback tardío y cancelación de enqueue fallido. Los adaptadores de nodo/gateway seleccionan la firma de callback según ESP-IDF 5.5 o anterior, pero esa compatibilidad solo está revisada en código: sigue pendiente compilar cada target con el IDF fijado por el proyecto.

## Pendientes que bloquean la verificación física

1. Compilar los targets con la versión ESP-IDF elegida y confirmar la firma condicional del callback (la API cambió entre 5.4 y 5.5); después verificar tiempos de callback y vencimiento de 500 ms en placas.
2. La ruta v3 del nodo y gateway está detrás de opciones Kconfig desactivadas por defecto. Habilitarla requiere provisionar MAC/canal correctos, `firmware_node_id`, ID y credencial del gateway, URL temporal y asignaciones; la MAC del nodo no se cambia desde la web.
3. El ACK de radio indica que el frame entró en la FIFO raw volátil de 64 tramas; no es commit central ni garantiza supervivencia a reinicio. El promedio ambiental y el caché local de mantenimiento (hasta 16 lecturas/5 h) también son RAM y se pierden al reiniciar.
4. El ciclo de sueño usa intervalo remoto/default y rendezvous, pero la lectura porcentual de batería no existe; el ADC/divisor/transistor, calibración y selección de intervalo no están integrados. Validar el circuito y consumo por separado antes de confiar en escalones de 10/20/40/60 min.
5. Implementar/verificar ADS1115 y calibración antes de reportar SEN0193 como humedad. No convertir lecturas crudas del SEN0193 a porcentaje sin calibración.
6. Probar en placas el registro local, página RSSI/promedio, solicitudes/órdenes/ACKs, pérdidas, reinicios, sleep/wake, lectura de sensores, y POST contra API/BD desechable. La revisión host no es una prueba extremo a extremo.
7. Provisionamiento del gateway: ID SQL y credencial individual se toman de `gateway_config.local.h` al compilar; la página local cambia Wi-Fi y URL base, no provisiona esas credenciales. El manifiesto API aporta assignments cuando hay conexión; ubicación y asociación se registran explícitamente en la web. No habilitar CCMP ni acceso de campo sin definir claves/autorización.

Hasta completar esas pruebas, llamar a este resultado **candidato de firmware**; no es una verificación E2E radio/API.
