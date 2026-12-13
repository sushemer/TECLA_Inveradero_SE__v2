# Escenarios de conectividad simulados en host

La prueba `connectivity_failure_scenarios_test.c` usa el dispatcher y la máquina de ciclo reales, con callbacks de radio simulados. Sirve para encontrar fallos de lógica antes de instalar, pero no emula Wi-Fi/HTTP, temporizadores de FreeRTOS, interferencia ni una placa ESP32.

## Resultados simulados

| Escenario | Resultado esperado y comprobado en el modelo host |
|---|---|
| API/Internet no disponible después de recibir muestras | El gateway conserva las tramas crudas en la FIFO RAM y solo las quita después de que el consumidor confirma cada una. Al volver la conexión, las reenvía en orden y conserva `boot_id`, `seq` y `sample_uptime_ms`. La fecha de recepción del servidor puede ser posterior; el tiempo de captura absoluto no se inventa. |
| FIFO central llena | La capacidad es 64 tramas. Al llegar otra, el modelo descarta la más antigua que no está en curso, mantiene la nueva y aumenta el contador. Un reinicio del gateway vacía esta FIFO volátil. |
| Nodo no registrado o MAC distinta | No se añade la trama a la FIFO ni se responde al nodo. El ID y la MAC tienen que coincidir con una vinculación explícita; observar una MAC no da de alta un equipo. |
| Tres nodos registrados envían una ráfaga intercalada | La FIFO conserva el orden en que el gateway procesó las seis tramas y mantiene el contador de secuencia independiente de cada nodo. Esto prueba el encolado, no la recepción simultánea por radio. |
| Nodo registrado, pero no recibe respuesta de gestión | Si falla el envío de respuesta, se repite el mismo heartbeat durante la ventana y el gateway reutiliza la respuesta almacenada. Si vence la ventana, el nodo no mide y cierra el ciclo para dormir. El nodo reintenta al 10 %, 20 % y 40 % de su intervalo normal: con 30 s son 3, 6 y 12 s; con 600 s, 60, 120 y 240 s. Después vuelve a su intervalo normal. El gateway no despierta por radio al nodo: calcula el vencimiento con un margen adicional del 20 %. |
| Nodos reportando en ráfaga | La cola acepta en orden de llegada y mantiene secuencias independientes por nodo. La prueba de host no puede representar colisiones RF ni garantizar recepción simultánea; el pequeño jitter de sueño solo reduce que nodos permanezcan sincronizados. |

## Límites que siguen abiertos

- La cola central del gateway es RAM, con capacidad 64; perder alimentación antes del POST confirmado pierde lo pendiente. El gateway sigue el canal del router al conectarse y vuelve al canal de respaldo si no consigue asociación; reintenta STA con esperas de 60 s, 2 min, 4 min y luego 5 min. Los nodos prueban el canal confirmado previamente y después barren el rango permitido para reencontrar al gateway; la política de secuencia tiene prueba host, pero la simulación no ejecuta Wi-Fi/ESP-NOW ni mide la reconexión real.
- El servidor asigna la hora de recepción. El nodo conserva `sample_uptime_ms` y secuencia, que permiten ordenar muestras del mismo arranque, pero no dan hora de calendario. Tras un reinicio del nodo comienza otro `boot_id`.
- La lista ID+MAC filtra dispositivos no vinculados, pero no autentica criptográficamente ni impide suplantar una MAC.
- Los escenarios de pérdida, reintento y ráfaga necesitan repetirse con placas para medir ventana real, colisiones, tiempos y recuperación del gateway.

## Ejecución host

El test se compila en un directorio de build externo con GCC C11 y `-Wall -Wextra -Werror`. Desde la raíz del repositorio, enlaza `gateway_dispatch.c`, `tecla_wire_v3.c`, `ciclo_nodo.c`, `retry_policy.c`, `battery_policy.c` y `battery_cadence.c` (esta última provee la política compartida de batería). No es un build ESP-IDF.

```powershell
$build = "$env:TEMP\tecla-connectivity-scenarios"
New-Item -ItemType Directory -Force -Path $build | Out-Null
gcc -std=c11 -Wall -Wextra -Werror `
  -Ifirmware/protocol/v3 -Ifirmware/comun/operacion `
  -Ifirmware/comun/protocolo -Ifirmware/nodo/src/power `
  firmware/protocol/v3/tests/connectivity_failure_scenarios_test.c `
  firmware/protocol/v3/gateway_dispatch.c `
  firmware/protocol/v3/tecla_wire_v3.c `
  firmware/comun/operacion/ciclo_nodo.c `
  firmware/nodo/src/power/retry_policy.c `
  firmware/gateway/src/diagnosticos/monitor_rssi.c `
  firmware/nodo/src/power/battery_policy.c `
  firmware/comun/operacion/battery_cadence.c `
  -lm -o "$build\connectivity_failure_scenarios_test.exe"
if ($LASTEXITCODE -ne 0) { throw "No compiló la simulación" }
& "$build\connectivity_failure_scenarios_test.exe"
```
