# Equipo: Nodo 2 con ESP32-C3

Esta guía describe el perfil de **nodo ambiental**: mide temperatura, humedad relativa y luz, y contempla el reporte de batería mediante un divisor resistivo. No es la guía del gateway ni del nodo SEN0193. Consulta [Gateway C5](gateway-c5.md), [Nodo 4 WROOM](nodo4-wroom.md) y [Alimentación y cableado](alimentacion-cableado.md) cuando corresponda.

El ESP32-C3 también se usa en los perfiles [Nodo 1 y Nodo 3](nodo1-y-3-c3.md), que comparten placa y DATA GPIO4, pero en su perfil base no activan el VEML7700. Por eso no deduzcas el conjunto de sensores solo del modelo C3 o del número del nodo.

> **Estado:** la placa ESP32-C3, sensores y pines descritos son un perfil soportado por el firmware y un circuito de referencia. No hay en el estado actual una prueba física completa que confirme todos estos componentes conectados en el primer equipo. Verifica modelo de placa y cableado antes de copiar conexiones.

## 1. Componentes y papel de cada uno

| Componente | Función | Estado en este perfil |
|---|---|---|
| ESP32-C3 SuperMini | Lee periféricos, ejecuta el firmware de nodo y puede enviar datos al gateway por ESP-NOW. | Perfil de firmware; revisar versión/serigrafía de placa física. |
| DHT22 | Temperatura y humedad relativa del aire. | Driver disponible; conexión y lectura de la unidad actual por confirmar. |
| VEML7700 | Iluminancia en lux. No mide PAR ni radiación fotosintéticamente activa. | Driver disponible; conexión y lectura de la unidad actual por confirmar. |
| Divisor resistivo de batería | Lleva una fracción de la tensión de la celda a ADC1 para estimar voltaje/porcentaje. | Perfil disponible; debe contrastarse con multímetro y resistencias reales. |
| Portapilas, switch y regulador | Alimentación de la placa según el circuito de referencia. | Consultar [Alimentación y cableado](alimentacion-cableado.md); no asumir que la celda instalada coincide con el dibujo. |

## 2. Pines y bus del perfil

![Mapa de pines de referencia para Nodo 2 y Nodo 4](imagenes/pines-por-perfil.svg)

| Señal | Pin/configuración de referencia | Notas |
|---|---|---|
| DHT22 DATA | GPIO4 por defecto | Puede cambiarse mediante `menuconfig`. Verifica el número serigrafiado y cómo numera GPIO la placa. |
| I²C SDA | GPIO5 | Valor de referencia para C3 cuando no se sobrescribe. |
| I²C SCL | GPIO6 | Valor de referencia para C3 cuando no se sobrescribe. |
| VEML7700 | Dirección I²C `0x10` | Comparte el bus I²C; no conectarlo a otra dirección sin revisar configuración. |
| Divisor de batería | ADC1_CH0/GPIO0 por defecto | C3 admite otros canales ADC1 configurables; no es señal del sensor ambiental. |

En el ESP32-C3, GPIO12–GPIO17 se reservan para flash según configuración de firmware/placa. No muevas periféricos a esos pines sin verificar el módulo concreto. El firmware comprueba algunos conflictos de pines en compilación, pero eso no reemplaza revisar la placa física.

## 3. Flujo del Nodo 2

```mermaid
flowchart LR
  subgraph Placa[ESP32-C3 · perfil Nodo 2]
    DHT[DHT22\nGPIO4]
    LUX[VEML7700\nI²C SDA5/SCL6]
    BAT[Divisor de batería\nADC1_CH0/GPIO0]
    NODE[Firmware de nodo\nlectura y validación]
    DHT --> NODE
    LUX --> NODE
    BAT --> NODE
  end
  NODE -. ESP-NOW solo con build y provisión compatibles .-> C5[Gateway C5]
```

## 4. Cómo entender las medidas

- **Temperatura:** se reporta con la unidad y validación del driver DHT22. No compares muestras tomadas en ubicaciones distintas sin registrar posición/ventilación.
- **Humedad relativa:** porcentaje del aire, no humedad del sustrato.
- **Iluminancia:** el VEML7700 entrega lux; no conviertas lux a PAR/PPFD con una equivalencia implícita.
- **Batería:** es estimación de voltaje y porcentaje según el rango configurado. El firmware promedia conversiones del mismo despertar; no mide capacidad restante ni conserva muestras ADC entre sueños.

Si el build usa sueño profundo, un nodo puede no emitir inmediatamente tras activarlo o cambiar una configuración. Confirma el momento del siguiente reporte y separa “sin lectura todavía” de “avería”.

## 5. Divisor de batería — valores de referencia

La arquitectura del firmware documenta como valores iniciales `R1 = 220 kΩ` desde batería positiva al punto medio y `R2 = 100 kΩ` del punto medio a GND. El punto medio llega a GPIO0/ADC1_CH0 en el perfil C3. La química y extremos porcentuales dependen de la celda real; no cambies de LiFePO₄ a Li-ion ni copies valores de porcentaje sin volver a calibrar.

La imagen [`referencia-alimentacion-nodo2.png`](imagenes/referencia-alimentacion-nodo2.png) es una composición gráfica de componentes y cableado propuesto, **no foto del Nodo 2 montado**. La secuencia física de reemplazo de batería está en [Alimentación y cableado](alimentacion-cableado.md).

## 6. Preparar un build

Desde la raíz del repositorio, activa el entorno ESP-IDF. Usa un directorio de build propio para C3, distinto al WROOM y al C5:

```powershell
$repo = (Get-Location).Path
$build = "$env:USERPROFILE\Documents\CodexBuilds\Invernadero\nodo2-c3"
Set-Location "$repo\firmware\nodo"
idf.py -B $build set-target esp32c3
idf.py -B $build menuconfig
idf.py -B $build build
idf.py -B $build -p COMx flash monitor
```

En `menuconfig`, selecciona únicamente los sensores cableados. Verifica target, GPIO DATA, pines I²C, dirección VEML7700 y canal/resistencias del divisor. Sustituye `COMx` por el puerto observado. `flash` modifica la placa: registra antes firmware/commit/configuración y guarda resultados de la sesión que vas a interrumpir.

## 7. Qué falta confirmar en Nodo 2

- Foto legible de la placa C3 y su revisión; vista superior e inferior.
- Foto de DHT22/VEML7700 y sus conexiones de alimentación/señal.
- Continuidad de SDA/SCL y DATA hasta el GPIO indicado.
- Batería instalada: química, voltaje/capacidad impresos, orientación y polaridad.
- Divisor: resistencias medidas, punto medio y voltaje comparado con multímetro.
- Build/commit que está realmente grabado y prueba local de los tres sensores.
- Radio y lectura visible en API/web, que aún no se deducen del perfil de código.

## Fuentes

- [Configuración de sensores](../../firmware/nodo/src/configuracion/configuracion_sensores.h)
- [Opciones ESP-IDF/Kconfig](../../firmware/nodo/src/Kconfig.projbuild)
- [Política de medición](../../firmware/nodo/src/sensors/MEASUREMENT_POLICY.md)
- [README de sensores del nodo](../../firmware/nodo/src/sensors/README.md)
- [Inventario general](inventario-hardware.md)
