# Nodo 4: perfil de instalación compilado

**Estado:** compilado para revisión. La calibración de humedad, pull-downs y medición de batería conservan pendientes físicos; el binario no certifica que el montaje esté listo para soldar.

## Perfiles

- `firmware/nodo/config/nodo4-wroom-sen0193.defaults`: instalación WROOM DevKit V1, ADS1115 `0x48`, SDA GPIO32/SCL GPIO33, sueño temporizado, consola de provisioning desactivada y respaldo inicial de `60 s`.
- `firmware/nodo/config/nodo4-wroom-sen0193-test.defaults`: prueba despierta con la cadencia de `30 s` que entrega el gateway/API.
- Ambos perfiles mantienen la configuración de radio y MAC STA del gateway fuera del archivo de perfil; para el build se combinó el preset con el `sdkconfig.node4` existente. El `firmware_node_id` sigue en NVS; no se inventó una identidad.

## Intervalo de lectura y sueño

El flujo existente recibe del gateway la cadencia válida, la guarda en NVS indexada por `firmware_node_id` y la recupera al siguiente arranque. El respaldo inicial de `60 s` solo aplica hasta la primera respuesta válida; con la cadencia actual informada de `30 s`, el valor del gateway sustituye el respaldo. En cada respuesta, el gateway autoriza si toca muestrear; tras el ciclo, el mismo intervalo guardado programa el sueño. El perfil de instalación fija jitter en `0 s`, sin sumar segundos aleatorios.

## Pendientes físicos

- Se conservaron los valores de humedad originales: A0 `2725/925 mV`, A1 `0/0`, A2 `0/0`, A3 `2712/977 mV`. No se interpolaron ni reemplazaron extremos.
- A0 presenta referencias secas distintas: preset `2725 mV`, `sdkconfig.node4` `2596 mV`, prueba aproximadamente `2718 mV`. A3 también difiere: preset `2712 mV`, prueba `2718 mV`. Las referencias mojadas A0 `925 mV` y A3 `977 mV` quedan como antecedentes hasta medir con el cableado final.
- A1 reportó cerca de `0.5 mV` y A2 cerca de `599 mV`, ambos sin calibración. Los indicadores `PRESENCE_VALIDATED` están apagados en A0–A3, pues la prueba no certificó entrada vacía frente a sonda conectada por canal.
- El preset declara pull-down de `47 kΩ` en A0–A3 como indica el perfil recibido. La prueba aún pide confirmar su montaje físico y efecto con las sondas.
- El perfil selecciona ADC1_CH0 (`GPIO36/VP`) y 16 conversiones, como documenta el ensayo. El `sdkconfig.node4` existente dice 10 conversiones. Se deja visible esa diferencia. El ensayo observó unos `454 mV` fuera del rango de porcentaje; falta medir el divisor y la batería con multímetro. No equivale a batería en 0 %.

## Registro API

El usuario confirma que la API pública conserva los sensores SQL 5–8 asignados al Nodo 4 y el vínculo activo al gateway. No se escribió en producción. La prueba local de rutas GET devolvió 404 en ese servicio; no se obtuvo lectura autenticada en vivo desde él. El informe del 8-dic que registraba una caída Wi-Fi del C5 corresponde a aquella ejecución y se conserva como antecedente histórico.

## Build

- ESP-IDF `5.5.2`, target `esp32`, selector legado `TECLA_NODO_ID=4`.
- Configuración efectiva: ESP-NOW activo, `TIMER_DEEP_SLEEP=y`, respaldo inicial `60 s`, jitter `0 s`, batería ADC1_CH0, 16 conversiones; consola de provisioning apagada.
- Binario: `C:/Users/SUSHEMER/Documents/CodexBuilds/Invernadero/nodo4-install-final-20261208/tecla_nodo.bin`.
- SHA-256: `3E74578D8CC6B480DCA65ED4222EFD7ECC2E888E5FEA2CF088B8D164B484D172`.
- Build completado. No se flasheó ni se conectó a una placa.

## Flash del 8-dic-2026

- Puerto COM4; chip ESP32-D0WD-V3 detectado.
- Solo se escribió la aplicación en `0x10000`; verificación de datos correcta.
- No se escribió NVS, bootloader ni tabla de particiones.
- La placa quedó en modo bootloader; el firmware no se arrancó.
## Antes de soldar o instalar

1. Confirmar pull-downs y correspondencia física de sonda/canal A0–A3.
2. Medir seco y mojado por canal en el montaje final; resolver las referencias secas discrepantes antes de usar porcentajes.
3. Confirmar el divisor de batería y GPIO36 con multímetro antes de confiar en porcentaje o autonomía.
4. En la puesta en marcha autorizada, confirmar que el gateway entrega y el nodo guarda la cadencia esperada. No reescribir la asignación SQL 5–8 ya confirmada.