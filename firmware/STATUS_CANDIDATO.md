# Estado del candidato de firmware (2026-11-30)

Este directorio contiene una base de firmware y módulos host-testables, no un firmware verificado físicamente. En esta revisión no se compila ESP-IDF ni se flashea. OTA queda fuera del alcance.

## Árbol activo y perfiles

Los proyectos ESP-IDF activos son `nodo/` y `gateway/`; comparten `protocol/v3/` y `comun/operacion/`. No hay un proyecto CMake activo bajo `Pruebas/`: sus árboles son prototipos históricos/aislados y no se deben confundir con el target `firmware/`.

`nodo/CMakeLists.txt` selecciona el ID de hardware heredado con `TECLA_NODO_ID=2|4` y deriva un perfil de sensor predeterminado (`DHT22_VEML7700` o `SEN0193_4CH_DECLARED`). `TECLA_SENSOR_PROFILE` se puede seleccionar explícitamente. El componente activo en `nodo/src/CMakeLists.txt` compila un solo `app_main.c` y un solo lector; las variantes cuyo nombre incluye `DESKTOP-BS27THB` no son referencias de CMake ni deben sumarse al target. Se conservan como archivos locales sin seguimiento.

`firmware_node_id` es identidad técnica independiente, cargada de NVS y requerida para iniciar el nodo. No se deriva del ID de perfil `TECLA_NODO_ID`, de una MAC STA ni de un ID SQL. Las MAC STA son identidades de transporte/allowlist configuradas localmente; no se fijan MAC de placas en este candidato.

## Configuración local encontrada (30 nov 2026)

En este checkout no existen `gateway/src/config/gateway_config.local.h` ni `nodo/src/configuracion/node_config.local.h`. Los ejemplos dejan SQL ID y clave de API vacíos, lista v3 estática en cero y MAC del gateway en cero. Los `sdkconfig` locales existen, pero `CONFIG_TECLA_GATEWAY_WIRE_V3_RADIO` y `CONFIG_TECLA_NODE_WIRE_V3_RADIO` están desactivados. Por tanto, la comunicación v3 descrita abajo no queda activa con la configuración actual: antes de compilar/flashear hacen falta identidades provisionadas, MAC real del gateway/nodos, canal coincidente, asignaciones y credenciales del gateway. El gateway no ofrece emparejamiento manual desde su página; usa manifiesto API, último registro NVS de ID/MAC o bindings estáticos compilados.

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
| Ciclo del nodo | FSM pura: rendezvous, lectura, frame retenido en RAM, ACK/NACK correlacionado, reintentos, decisión de sueño | Parcial: `radio_dispatch_test` cubre FSM/ACK mock | `nodo/src/sensors/MEASUREMENT_POLICY.md` | No | Conectar FSM a ciclo periódico activo y comprobar recuperaciones |
| Radio/ACK v3 | Nodo reintenta el mismo frame y correlaciona ACK con `firmware_node_id`, `boot_id`, `seq`; gateway autoriza bindings ID+MAC | Pasó `radio_dispatch_test` con radio mock | `protocol/v3/` | No | CCMP, interoperabilidad y pérdida de paquetes físicos |
| Descubrimiento gateway→API | Un `CAPABILITIES` no vinculado se convierte en candidato y se reporta autenticado al endpoint de observaciones; no vincula ni acepta órdenes/lecturas | El JSON del candidato pasó test host GCC estricto; transporte HTTP no probado | `gateway/src/discovery/README.md`, `gateway/src/app/app_main.c` | No | Probar con API temporal; la cola es RAM de 8 candidatos y requiere ID/clave/API configurados |
| Adquisición de MAC | Gateway imprime su MAC STA; el nodo la imprime después de iniciar ESP-NOW v3 | Revisión de código | `nodo/src/app/app_main.c`, `gateway/src/app/app_main.c`, headers `*.example.h` | No | La configuración local actual tiene v3 desactivado; habilitarlo para leer la MAC del nodo, registrar MACs físicas y definir CCMP |
| ACK del gateway | Scope 1 significa buffer local volátil; scope 3 deniega por caché llena. `esp_now_send()==ESP_OK` solo indica aceptación local de envío | Pasó `radio_dispatch_test`; solo semántica mock | `protocol/v3/gateway_dispatch.c` | No | No confundirlo con commit en NVS, API o entrega física del ACK |
| Cola de telemetría | V2 conserva FIFO de 8 en RAM; v3 opcional asigna slots con el manifiesto, publica lecturas crudas en `/lecturas` y retira la cabeza tras respuesta completa por elemento | `telemetry_bridge_test` y `reading_average_test` pasaron en GCC host; no prueban el cliente HTTP/ESP-IDF | `gateway/src/telemetry/`, `gateway/src/app/app_main.c`, `API_GATEWAY_V1.md` | No | La FIFO v3 de 64 frames es volátil; una cabeza sin mapping o una caída de red bloquea las siguientes. Probar transporte/API en hardware |
| Cola de comandos | FIFO activa NVS y deadletters con estados, leases, ACK y reconciliación | No ejecutado en esta revisión | `gateway/src/queue/README.md` | No | Consumidor status/lease/dispatch, envío de comando, ACK radio y página local |
| RSSI/página local | RSSI v2/v3 por nodo en RAM y endpoints locales; la página muestra registro, capacidades, último reporte, intercambio de instrucción/ACK, RSSI, promedio y red | Sintaxis JavaScript de la página revisada; no ejecutada en ESP32 | `gateway/src/network/web_server/README.md`, `gateway/src/diagnostics/` | No | Verificar SoftAP, navegador y enlace real; el inventario detallado de sensores no sobrevive reinicio si no llega un manifiesto API nuevo |
| Promedio ambiental | Ventana RAM v3 de 5 h; conserva hasta las 5 muestras válidas más recientes por serie y solo calcula media con 5; dedupe por boot/seq | La prueba C host anterior cubrió promedio y dedupe; no se volvió a ejecutar tras el último delta de integración | `gateway/src/diagnostics/READING_AVERAGE_SPEC.md` | No | Memoria/tiempo reales y frames de nodos; RSSI, mantenimiento e inválidos quedan fuera |
| Batería/sueño | Selección pura de intervalo por porcentaje y puerta de mV calibrada; el target activo no mide batería ni llama deep sleep | Pasó `policy_test` con entradas sintéticas | `nodo/src/sensors/MEASUREMENT_POLICY.md` | No | ADC, química/divisor/calibración y medición bajo carga; no autorizar sueño desde porcentaje sintético |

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

En la integración de telemetría se volvieron a compilar con GCC C11 `-Wall -Wextra -Werror` y a ejecutar en PowerShell x86 las pruebas actuales `telemetry_bridge_test` y `reading_average_test`; ambas pasaron. La primera comprueba traducción del manifiesto/slot a IDs SQL, unidades, hashes, valores inválidos, límites, outcomes incompletos y JSON de API; la segunda comprueba las cinco muestras válidas más recientes, ventana, duplicados y reinicio. Son pruebas de los módulos C host, no del task HTTP dentro de ESP-IDF.

## Pendientes que bloquean la verificación física

1. Completar el ciclo periódico del nodo; `nodo/src/app/app_main.c` hoy inicializa, hace rendezvous y toma una muestra si el gateway la solicita, pero retorna sin programar el siguiente despertar ni entrar en deep sleep.
2. El ACK de telemetría por radio solo confirma copia en buffer volátil, no el commit central. La nueva tarea HTTP elimina la trama tras resolver la respuesta API, pero esa confirmación central no vuelve al nodo; la FIFO de 64 tramas tampoco sobrevive reinicios.
3. Conectar la cola durable de comandos con endpoints, leases y transporte de órdenes.
4. Provisionar MACs localmente después de leerlas de las placas; no inferirlas de este repositorio ni usar la MAC como autorización criptográfica. CCMP está desactivado.
5. Implementar ADS1115 y calibración antes de reportar SEN0193 como humedad. El field de batería permanece ausente y deep sleep debe seguir condicionado a medición/calibración física.
6. Compilar targets ESP-IDF, flashear, comprobar páginas locales y ensayar radio, ACK/NACK, reinicio, pérdida de enlace y POST real de telemetría en hardware/API desechable.
7. Provisión del gateway: hoy el ID SQL y la clave individual de API se toman de `gateway_config.local.h` al compilar; la página local solo cambia Wi-Fi y URL base, no provisiona esas credenciales. El manifiesto API aporta las asignaciones cuando hay conexión; la página local no es el formulario de registro web.

Hasta completar esas pruebas, llamar a este resultado **candidato de firmware**; no es una verificación E2E radio/API.
