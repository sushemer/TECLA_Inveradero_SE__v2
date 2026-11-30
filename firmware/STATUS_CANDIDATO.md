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
| Nodo 4 | ESP32-WROOM | SEN0193 x4 declarado | Sin driver ADS1115 activo; devuelve error/NaN, no humedad |

## Recorrido y estado comprobable

| Área | Implementado en código | Host-tested | Documentado | Hardware-tested | Pendiente |
|---|---|---|---|---|---|
| Wire v3 | Codificación/decodificación bytewise, validación de payload y tamaños | Pasó `wire_v3_test` (GCC) | `protocol/v3/` | No | Compatibilidad con nodos y gateway reales |
| Identidad del nodo | Carga desde NVS; modo seguro sin ID; consola opcional de provisioning | No ejecutado en esta revisión | `nodo/src/storage/` | No | Provisionar y recuperar ID en placa |
| Muestreo | Una lectura DHT22 por llamada; VEML7700 integración 100 ms y espera 120 ms | No prueba física; política host sí pasó | `nodo/src/sensors/MEASUREMENT_POLICY.md` | No | Ciclo periódico; verificar drivers y tiempos en hardware |
| Ciclo del nodo | FSM pura: rendezvous, lectura, frame retenido en RAM, ACK/NACK correlacionado, reintentos, decisión de sueño | Parcial: `radio_dispatch_test` cubre FSM/ACK mock | `nodo/src/sensors/MEASUREMENT_POLICY.md` | No | Conectar FSM a ciclo periódico activo y comprobar recuperaciones |
| Radio/ACK v3 | Nodo reintenta el mismo frame y correlaciona ACK con `firmware_node_id`, `boot_id`, `seq`; gateway autoriza bindings ID+MAC | Pasó `radio_dispatch_test` con radio mock | `protocol/v3/` | No | CCMP, interoperabilidad y pérdida de paquetes físicos |
| Adquisición de MAC | Gateway lee e imprime su STA MAC; nodo activo no lee ni imprime la propia; plantillas tienen ceros marcadores | Revisión de código | `nodo/src/radio/`, `gateway/src/app/app_main.c`, headers `*.example.h` | No | Leer y registrar MACs STA físicas después de conectar placas; CCMP sigue pendiente |
| ACK del gateway | Scope 1 significa buffer local volátil; scope 3 deniega por caché llena. `esp_now_send()==ESP_OK` solo indica aceptación local de envío | Pasó `radio_dispatch_test`; solo semántica mock | `protocol/v3/gateway_dispatch.c` | No | No confundirlo con commit en NVS, API o entrega física del ACK |
| Cola de telemetría | V2 usa FIFO de 8 en RAM y confirma después de HTTP 2xx; v3 dispatcher usa FIFO volátil de 64 frames | No acredita reinicios ni extremo a extremo; el flujo v3 no tiene consumidor HTTP | `gateway/src/queue/README.md`, `protocol/v3/gateway_dispatch.h` | No | Drenar v3 a API de forma idempotente y resolver reintentos/ACK central |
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
foreach ($id in @(1, 2, 4)) { Build-And-Run "profile_matrix_$id" @("$repo\firmware\nodo\tests\profile_matrix_test.c") @() @("TECLA_SENSOR_PROFILE_ID=$id") }
```

Resultados de la revisión host anterior: se reportaron `wire_v3_test`, `radio_dispatch_test`, `policy_test`, `reading_average_test` y perfiles 1/2/4 aprobados; el promedio incluye la regresión de tres valores finitos `FLT_MAX`. En la presente revisión se hicieron cambios posteriores en dispatch, rendezvous, página y política de promedio, pero no se compilaron ni se ejecutaron pruebas C por instrucción. La simulación Python externa pasó los escenarios de registro ID+MAC, cadencia/modos, respuesta repetida, ACK correlacionado, cinco muestras más recientes, deduplicación, expiración, reinicio y FIFO llena. También pasó `node --check` sobre el JavaScript extraído de la página local y `git diff --check` no reportó errores de whitespace. La simulación no ejecuta el firmware C. Ninguna prueba host demuestra ESP-IDF, radio, API ni hardware.

## Pendientes que bloquean la verificación física

1. Completar el ciclo periódico del nodo; `nodo/src/app/app_main.c` hoy inicializa, hace rendezvous y toma una muestra si el gateway la solicita, pero retorna sin programar el siguiente despertar ni entrar en deep sleep.
2. Definir el ACK terminal v3 y el punto de persistencia. El ACK v3 actual solo confirma copia en buffer volátil; no se conecta a la FIFO NVS de comandos ni a envío central de telemetría.
3. Conectar la cola durable de comandos con endpoints, leases y transporte de órdenes.
4. Provisionar MACs localmente después de leerlas de las placas; no inferirlas de este repositorio ni usar la MAC como autorización criptográfica. CCMP está desactivado.
5. Implementar ADS1115 y calibración antes de reportar SEN0193 como humedad. El field de batería permanece ausente y deep sleep debe seguir condicionado a medición/calibración física.
6. Compilar targets ESP-IDF, flashear, comprobar páginas locales y ensayar radio, ACK/NACK, reinicio y pérdida de enlace en hardware.

Hasta completar esas pruebas, llamar a este resultado **candidato de firmware**; no es una verificación E2E radio/API.
