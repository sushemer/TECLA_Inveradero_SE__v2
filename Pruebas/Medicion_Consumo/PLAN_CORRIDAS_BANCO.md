# Plan de corridas para medir consumo

Este plan explica cómo usar el banco de consumo Prueba 4, ubicado en la ruta preservada `Pruebas/Prueba_3`. Cada corrida usa un perfil de placa y un modo. El firmware no recorre automáticamente las filas de la hoja. Cambia una opción en `menuconfig`, compila y ejecuta la corrida; registra el resultado solamente en la fila indicada.

## Configuración de la placa

Elige el target ESP-IDF y luego el perfil en `Prueba 4 > Placa y perfil físico`:

| Placa que se está midiendo | Target | Perfil |
|---|---|---|
| Nodo 1 o 3, C3 SuperMini | `esp32c3` | `ESP32-C3 SuperMini: nodo 1 o 3 (DHT22)`; activa el ID 3 solo para Nodo 3 |
| Nodo 2, C3 SuperMini | `esp32c3` | `ESP32-C3 SuperMini: nodo 2 (DHT22 + VEML7700)` |
| Nodo 4, DevKit/WROOM-32 | `esp32` | `ESP32 DevKit / WROOM-32: nodo 4 (ADS1115 + cuatro SEN0193)` |

El perfil no selecciona una fila por sí mismo; describe la placa y los sensores que puede leer el banco. El modo determina el estado que ejecutará.

## Corridas de estados de placa

Para cada nodo ejecuta estas cuatro corridas por separado. Conserva el mismo target y perfil; cambia solamente `Prueba 4 > Modo de prueba`.

| Corrida | Modo en menuconfig | Ajustes | Fila de Consumo real |
|---|---|---|---:|
| CPU activa | `CPU activa, radio apagada` | Ventana 60 s; espera inicial 5 s | C3: 3; WROOM: 17 |
| TX | `ESP-NOW: transmisión periódica` | Canal común 1; intervalo 1000 ms; ventana 60 s. La otra placa corre RX en el mismo canal | C3: 4; WROOM: 18 |
| RX | `ESP-NOW: recepción continua` | Canal común 1; ventana 60 s. La otra placa transmite cada 1000 ms | C3: 5; WROOM: 19 |
| Deep Sleep | `Deep sleep sostenido` | Desactiva despertar por timer; duerme hasta reset manual | C3: 6; WROOM: 20 |

En TX mide la placa que transmite; la segunda placa solo es contraparte y debe usar una fuente distinta. Para RX, invierte los papeles. Si quieres registrar la actividad de ambos equipos, haz dos corridas, una por placa bajo medición.

## Corrida de “transmitir y luego esperar RX”

En la placa bajo medición selecciona el perfil que corresponda y `Ciclo: leer sensores, comunicar opcionalmente y esperar/dormir`. Desactiva lecturas de sensores que no necesites, activa:

1. `Enviar una trama broadcast en cada ciclo normal`.
2. `Abrir ventana de recepción en cada ciclo normal`.
3. Deja apagado `Escuchar antes de transmitir cuando ambos están activos` para el orden **TX → RX**.
4. Usa canal 1 y ventana RX de 5 s para empezar. Mantén la contraparte en TX periódico en el mismo canal durante la ventana.
5. Deja deep sleep desactivado durante esta prueba inicial. Después puedes activarlo y repetir para medir el ciclo con sueño.

Esta corrida permite medir el consumo de la secuencia TX → espera/escucha y observar si llegan tramas. Para probar **RX → TX**, activa `Escuchar antes de transmitir`. El paquete es de laboratorio y broadcast: esta prueba no implementa solicitud/respuesta dirigida ni ACK del protocolo de producto.

`Ciclo normal` repite el trabajo según `Espera entre lecturas`. Esa espera ocurre después de las lecturas y la radio; con deep sleep, el equipo se reinicia al despertar. El intervalo entre dos lecturas incluye trabajo y arranque. No asumas que coincide con el valor de espera ni con los 10 min de la hoja.

## Corridas de sensores y ramas

Las opciones en `Sensores que se leerán en ciclo normal` activan o desactivan las llamadas a los drivers. No desconectan físicamente la alimentación. La corriente tomada en la entrada del nodo suma todos los componentes conectados; no sirve para llenar una fila individual si las demás ramas siguen alimentadas.

| Fila | Perfil/modo para generar actividad | Qué hace la prueba | Qué hace falta para registrar consumo individual |
|---:|---|---|---|
| 7–8 VEML7700 | Nodo 2, ciclo normal; solo lectura VEML habilitada | Enciende el sensor por registro, espera 120 ms, lee y solicita shutdown | Medir la rama VCC del VEML; un DMM lento puede no separar lectura y shutdown |
| 9 TPS63020 3v3 | Perfil donde esté físicamente instalado | El banco no conmuta el convertidor | Medir su rama según circuito confirmado y cargas aguas abajo identificadas |
| 10–11 ADS1115 | Nodo 4, ciclo normal; ADS habilitado y canales requeridos activados | Conversión single-shot a 128 SPS; el ADS entra a power-down entre conversiones single-shot | Medir rama ADS con registro temporal si se quieren separar conversión y reposo |
| 12 Divisor de batería | Perfil donde esté conectado | No hay conmutación del divisor en el banco | Medir su rama física; el firmware no lo desconecta |
| 13–14 DHT22 | Nodo 1/2/3, ciclo normal; DHT22 habilitado | Lee el sensor y espera el intervalo del ciclo; no corta su VCC | Medir la rama DHT; la lectura es breve para un DMM común |
| 15–16 SEN0193 | Nodo 4, ciclo normal; ADS y un canal SEN0193 habilitados | Lee ADC crudo del canal; no convierte a humedad ni corta VCC del SEN0193 | Medir la rama del sensor para separar actividad y espera; calibrar antes de convertir a humedad |
| 21 TPS63020 5v | Perfil donde esté físicamente instalado | El banco no conmuta el convertidor | Medir la rama con su carga aguas abajo identificada |
| 22–23 Pull-up 10 kΩ | Perfil donde esté conectada | El banco no controla ni aísla la resistencia | Medir la rama/caída en los estados alto/bajo confirmados del circuito |

La duración de una lectura y el intervalo entre lecturas son magnitudes distintas. Usa el intervalo configurado para generar actividad repetible, pero registra la duración activa solo si la cronometra o captura un instrumento. No uses el valor supuesto de la hoja como resultado medido.

## Ejecutar desde PowerShell

Usa un directorio de compilación separado para cada familia de target. `menuconfig` conserva las selecciones en ese directorio; antes de cada corrida cambia el modo y compila otra vez. Los siguientes comandos preparan/compilan, pero no flashean:

```powershell
$repo = 'C:\Users\SUSHEMER\OneDrive\Documentos\GitHub\TECLA\INVERNADERO\TECLA_Inveradero_SE__v2'
$c3 = Join-Path $env:TEMP 'prueba3-esp32c3'
$wroom = Join-Path $env:TEMP 'prueba3-esp32'

# Una vez por familia de placa
idf.py -C "$repo\Pruebas\Prueba_3" -B $c3 set-target esp32c3
idf.py -C "$repo\Pruebas\Prueba_3" -B $wroom set-target esp32

# Para cada corrida, abre el build correspondiente, cambia perfil/modo/opciones,
# guarda y compila. Repite menuconfig + build al cambiar de modo.
idf.py -C "$repo\Pruebas\Prueba_3" -B $c3 menuconfig
idf.py -C "$repo\Pruebas\Prueba_3" -B $c3 build

# Para Nodo 4, usa el build WROOM y selecciona su perfil.
idf.py -C "$repo\Pruebas\Prueba_3" -B $wroom menuconfig
idf.py -C "$repo\Pruebas\Prueba_3" -B $wroom build
```

Antes de `flash`, confirma target, placa, GPIO, alimentación y cableado. No cambies el `sdkconfig` local compartido para “guardar” un resultado: registra target, perfil, modo, opciones, canal, intervalos, instrumento y fila en una hoja/log de corrida aparte.

## Estado inicial observado

En la revisión, el `sdkconfig` local del proyecto mostraba `esp32c3`, perfil Nodo 1/3, modo CPU activa y ventana de 60 s. Esa selección corresponde solo a la corrida CPU de C3 (fila 3), no a una secuencia de filas. El archivo local no se modifica en este plan.
