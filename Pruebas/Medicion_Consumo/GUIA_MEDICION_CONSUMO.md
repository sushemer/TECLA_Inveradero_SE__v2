# Guía de banco para consumo por estado

Fecha de revisión del firmware: 2026-11-30. Este documento prepara la medición; **no contiene resultados físicos**. No editar la hoja Google durante la toma de datos.

## Archivos que abrir

- `Pruebas/Prueba_3/README.md`: configuración del banco de firmware aislado.
- `Pruebas/Prueba_3/main/Kconfig.projbuild`: banderas `PRUEBA_*`.
- `Pruebas/Prueba_3/main/inicio_prueba.c`: ventana activa, lecturas, apagado de radio y entrada real a deep sleep.
- `Pruebas/Prueba_3/main/comunicacion/prueba_espnow.c`: recepción continua y transmisión broadcast de laboratorio.
- `Pruebas/Prueba_3/main/sensores/lectura_veml7700.c`, `lectura_ads1115.c`, `lectura_dht22.c`: ciclos de sensor del banco aislado.
- `firmware/nodo/src/app/app_main.c` y `firmware/nodo/src/sensors/lectura_sensores.c`: firmware de nodo activo para contrastar capacidades.
- `firmware/nodo/src/sensors/README.md`, `MEASUREMENT_POLICY.md` y `firmware/STATUS_CANDIDATO.md`: perfil y limitaciones activos.
- `Pruebas/Medicion_Consumo/registro_plantilla.csv`: una línea por cada fila 3–23 de “Consumo real”.

banco de consumo Prueba 4 (ruta preservada `Pruebas/Prueba_3`) es un proyecto ESP-IDF aislado y no forma parte del CMake activo de `firmware/nodo` ni de `firmware/gateway`. No copies su código al firmware principal para medir.

## Auditoría: qué firmware representa cada placa

| Elemento | Evidencia del repositorio | Uso para medición |
|---|---|---|
| Nodo 2, ESP32-C3 | El CMake activo selecciona perfil DHT22 + VEML7700; el lector activo tiene drivers para ambos. | La app activa toma una muestra y retorna. Para aislar estados, usar el banco `Prueba_3`, después de confirmar el montaje físico. |
| Nodo 4, ESP32-WROOM-32 | Perfil declara SEN0193, pero `lectura_sensores.c` avisa que no está integrado ADS1115 y entrega error/NaN. | El firmware activo no produce una lectura ADS1115. `Prueba_3` incluye driver experimental de ADS1115 y registra ADC/mV crudos; eso sirve para ejercicio de banco, no valida firmware de producto. No convertir SEN0193 a humedad sin calibración. |
| Gateway | Proyecto ESP-IDF aparte, orientado a ESP-NOW/Wi-Fi, red, colas y servidor local. Sus `tests/` son host tests. | No usar el binario del gateway para llenar las filas del WROOM como nodo 4. Si la placa física del gateway es WROOM, medirla como gateway solo con una prueba aparte; no hay estado de consumo equivalente definido en estas filas. |
| Deep sleep productivo | La app activa del nodo no llama `esp_deep_sleep_start()` ni ejecuta ciclo periódico. | Solo se puede medir el estado del chip dormido con la configuración de deep sleep de `Prueba_3`; no presentar ese resultado como consumo actual del firmware activo. |

Pruebas existentes a reutilizar, sin sobrescribir: banco de consumo Prueba 4 (ruta preservada `Pruebas/Prueba_3`) para banco aislado; `Pruebas/Prueba_2/Nodo_Negro` para lectura DHT22 y ESP-NOW de referencia; `Pruebas/Prueba_1/Nodo` y `Pruebas/Prueba_1/Gate` como ejemplos ESP-NOW históricos; tests host de nodo (`policy_test.c`, `profile_matrix_test.c`, `ciclo_nodo_test.c`) y gateway/protocolo (`reading_average_test.c`, `telemetry_cache_test.c`, `rssi_monitor_test.c`, `gateway_registry_test.c`, `radio_dispatch_test.c`, `wire_v3_test.c`). Los tests del gateway no miden corriente ni ejecutan ESP-IDF.

## Qué valor mide el multímetro

- **Corriente total de entrada:** inserta el multímetro en serie entre el positivo de la fuente y el positivo de entrada del conjunto que quieres medir. Con el equipo apagado, abre ese conductor y conecta: fuente `+` → punta roja en jack `mA/µA` del instrumento → entrada `+` del equipo; el retorno negativo sigue conectado normalmente. Punta negra en `COM`. Usa el jack/rango con fusible adecuado, comienza por el rango de corriente más alto compatible y baja de rango solo apagando el circuito.
- **Corriente de rama:** solo si esa rama está identificada físicamente y puede abrirse sin alterar otras rutas, inserta el instrumento en serie con el `VCC` de esa carga. Una medida en la entrada de batería suma placa, regulador, radio, sensores y fugas conectadas; no separa los componentes.
- **Nunca** conectes el multímetro configurado como amperímetro en paralelo con batería, 3.3 V, 5 V ni entre VCC y GND. Eso equivale a un cortocircuito. Para medir voltaje cambia a modo voltímetro y conecta en paralelo; no uses esa lectura como corriente.
- Antes de medir, confirma polaridad, rango y fusible del instrumento. No conectes/desconectes puntas de corriente con la placa energizada. El arranque puede producir un pico que funda el fusible o saque la placa del rango; si el instrumento no tolera la corriente de arranque, no lo uses en serie.
- El repositorio contiene proyectos de Proteus y nombres de GPIO, pero no evidencia suficiente de que el cableado físico actual coincida con esos proyectos ni confirma el punto físico de entrada exacto de las placas. Por eso, el punto universal indicado arriba es el corte del positivo de la fuente del conjunto. No se asignan números de pin de alimentación hasta verificar la placa y el esquema físico. USB puede alimentar la placa por una ruta paralela: desconecta USB/VBUS durante la medida de corriente de batería, o el amperímetro puede quedar puenteado. No unas dos fuentes en paralelo.
- Para registrar la columna D de la hoja, convierte mA a µA multiplicando por 1000 y anota el rango/unidad originales. Registra valor estabilizado y, si el instrumento lo permite, promedio, mínimo/máximo y método. No rellenes con catálogo, datasheet o simulación como si fueran mediciones reales.

## Picos de radio y promedios

El DMM común suele actualizar la pantalla mucho más despacio que una ráfaga ESP-NOW. La lectura mostrada durante TX/RX puede perder el pico, fluctuar o representar un promedio interno desconocido. No tomes el máximo de pantalla como pico real ni inventes resolución temporal.

- Para RX continuo, mide después del tiempo de arranque y reporta lectura estable del estado escucha; prueba sin transmisión y con canal común configurado.
- Para TX, el banco envía broadcast a intervalos configurables. Si el DMM documenta modo promedio/integración, conserva el intervalo TX, la ventana de integración y el número aproximado de tramas incluidas. Si no puedes observar el promedio repetible, deja la corriente TX como “no resuelta por DMM” y usa un registrador de corriente/fuente con captura o shunt e instrumento de ancho de banda apropiado disponible en el laboratorio. No se prescribe un ancho de banda o precisión sin conocer el instrumento.
- Una lectura puntual de DMM no separa energía de transmisión de CPU/radio y regulador. Para un promedio de ciclo, calcula a partir de mediciones de estados y duraciones verificadas, o usa un registro de corriente que abarque ciclos completos. Mantén separados promedio, pico medido y pico no capturado.

## Preparación y configuración del banco

banco de consumo Prueba 4 (ruta preservada `Pruebas/Prueba_3`) ahora separa perfil físico y modo de operación en `main/Kconfig.projbuild`. No instala dependencias ni flashea. `idf.py` no estaba disponible en esta sesión, así que el build ESP-IDF sigue pendiente. Si ya tienes ESP-IDF, usa builds separados fuera del repo:

```powershell
$repo = 'C:\Users\SUSHEMER\OneDrive\Documentos\GitHub\TECLA\INVERNADERO\TECLA_Inveradero_SE__v2'
$c3 = Join-Path $env:TEMP 'prueba3-esp32c3'
$wroom = Join-Path $env:TEMP 'prueba3-esp32'

idf.py -C "$repo\Pruebas\Prueba_3" -B $c3 set-target esp32c3
idf.py -C "$repo\Pruebas\Prueba_3" -B $c3 menuconfig
idf.py -C "$repo\Pruebas\Prueba_3" -B $c3 build

idf.py -C "$repo\Pruebas\Prueba_3" -B $wroom set-target esp32
idf.py -C "$repo\Pruebas\Prueba_3" -B $wroom menuconfig
idf.py -C "$repo\Pruebas\Prueba_3" -B $wroom build
```

En `menuconfig`, el target `esp32c3` ofrece nodos 1/3 (DHT22) o nodo 2 (DHT22 + VEML7700); el target `esp32` ofrece nodo 4 (ADS1115 + cuatro SEN0193). Nodo 1 y 3 comparten el mismo código y perfil, solo cambia el ID. Cambia GPIO DHT22 y SDA/SCL en el menú `Pines` si el montaje físico verificado usa otros. Los valores iniciales son C3: DHT GPIO4, SDA5, SCL6; DevKit/WROOM: DHT GPIO4, SDA21, SCL22. Confirma la placa exacta, cableado, direcciones I²C, polaridad y rails antes de energizar; no flashees hasta tener eso revisado.

### Elegir el modo según la fila

El menú ofrece cinco modos excluyentes:

| Estado/uso | Modo seleccionado | Resultado |
|---|---|---|
| CPU activo | `CPU activa, radio apagada` | Bucle de cálculo sin lecturas ni radio por software. Las ramas de sensores conectadas pueden seguir alimentadas. Ventana finita; 0 = indefinida. |
| ESP-NOW TX | `ESP-NOW: transmisión periódica` | Broadcast de laboratorio al intervalo configurado. El estado de `esp_now_send()` solo dice si se aceptó localmente. |
| ESP-NOW RX | `ESP-NOW: recepción continua` | Radio escucha en el canal fijado; ventana finita o 0 = indefinida. Cuenta tramas sin validar protocolo. |
| Deep Sleep | `Deep sleep sostenido` | Sin timer por defecto: duerme hasta reset físico. Si activas timer, reinicia y vuelve a dormir, generando ráfagas de arranque. |
| Lecturas repetidas/comunicación | `Ciclo normal` | Lee sensores del perfil, puede enviar una trama y abrir una ventana RX en orden configurable; luego espera o entra a deep sleep. |

Para llenar por separado las cuatro filas de ESP32, mide CPU, TX, RX y sueño en corridas distintas. TX debe tener un receptor de laboratorio en el mismo canal; RX requiere un transmisor. La trama no valida el protocolo de producción ni confirma ACK. Durante deep sleep la radio está apagada, así que no puede recibir: gateway y nodo deben coincidir en la ventana despierta de un ciclo normal.

En ciclo normal, `Espera entre lecturas` se aplica **después** del trabajo; la lectura siguiente queda separada por lectura + comunicación + espera/arranque. Tras TX, el banco conserva la radio activa por el margen `Mantener radio activa después de transmitir` (100 ms iniciales) porque `esp_now_send()` no espera a que termine el envío físico. Ese margen es un parámetro de prueba, no una duración ya validada. Si activas deep sleep, el timer también empieza después de la actividad; el periodo real entre lecturas incluye boot y trabajo, y no equivale automáticamente a los 10 min de la hoja. Registra el periodo observado. `Ventana RX por ciclo` y `TX en cada ciclo` son independientes y por defecto apagados.

El banco no corta alimentación a los sensores. En nodo 4 el driver lee ADC crudo/mV de ADS1115 a 128 SPS; no hay conversión a humedad calibrada. Si el SEN0193 permanece conectado a 3,3 V, puede consumir durante espera: confirma la rama física y mide, no tomes cero de catálogo. El firmware de nodo 4 activo todavía no integra ADS1115; este código solo prepara la medición aislada.

En `Sensores que se leerán en ciclo normal` se pueden apagar rutinas individuales (p. ej. leer solo VEML7700 o un canal SEN0193), pero eso solo evita inicializar/leer el driver: **no interrumpe la alimentación física**. CPU/TX/RX/deep sleep tampoco apagan automáticamente los rails externos. Para el consumo de una carga separada, mide su rama en serie con la placa apagada al insertar las puntas; para la corriente total, conserva el montaje conectado y registra qué cargas siguen alimentadas.

Para probar lecturas funcionales, deja `Imprimir resultados de sensores por UART` encendido. Para corriente más estable, apágalo y reduce también el nivel de logs del ESP-IDF tras verificar configuración: UART y logs cambian el consumo. Desconecta USB/VBUS durante la medida de batería para no puentear el amperímetro; si necesitas consola, usa adaptador UART sin VBUS y con GND común.

No se ejecutó el build ni se flasheó hardware en esta sesión. Las mediciones de corriente, picos TX, recepción real y deep sleep físico siguen pendientes.
## Correspondencia a “Consumo real” y política para tiempos

La plantilla CSV reproduce las etiquetas y valores de E/F leídos en filas 3–23. Esos tiempos son **supuestos actuales**: no escribirlos como tiempos confirmados. Las pruebas de una transición pueden medir duración con cronómetro/log serial, pero el intervalo del sistema requiere configuración/ciclo activo real o una política documentada. El firmware de nodo activo actual usa 600 s por defecto, pero no ejecuta ciclo periódico ni deep sleep; el banco de prueba usa su propia configuración. Además, el banco expresa la duración de deep sleep en segundos enteros (por defecto 600 s), y la hoja propone 599,1 s y 594,6 s: el banco no reproduce esos decimales directamente. La rutina VEML del banco espera 120 ms, no los 25 ms de la fila 7; el ADS1115 realiza una conversión single-shot a 128 SPS (aprox. 7,8 ms nominales más sondeo/I²C), no una actividad de 0,5 s; el DHT22 usa pulsos de microsegundos/milisegundos y no bloquea 2 s como duración fija. Para esos estados, mide duración con captura adecuada o registra la discrepancia; no copies la duración de fila como si fuera el tiempo ejecutado. El periodo entre lecturas se controla aparte y no está medido por una lectura aislada. Cada registro debe decir qué fuente verificó el tiempo.

| Fila | Componente/acción |
|---:|---|
| 3 | ESP32 C3 SuperMini / CPU activo |
| 4 | ESP32 C3 SuperMini / ESP-NOW TX |
| 5 | ESP32 C3 SuperMini / ESP-NOW RX |
| 6 | ESP32 C3 SuperMini / Deep Sleep |
| 7–8 | VEML7700 / medición, shutdown |
| 9 | TPS63020 3v3 / salida regulada |
| 10–11 | ADS1115 / Conversión, Power-down |
| 12 | Divisor de batería |
| 13–14 | DHT22 / medición, espera |
| 15–16 | SEN0193 / medición, espera |
| 17–20 | ESP32-WROOM-32 / CPU activo, ESP-NOW TX, ESP-NOW RX, Deep Sleep |
| 21 | TPS63020 5v / salida regulada |
| 22–23 | Resistencia 10 k ohms / medición, espera |

## Capacitores, reguladores y ramas

No hay fila separada para cada capacitor. Su carga inicial aparece como transitorio al energizar; fuga y corriente de alimentación se incluyen en la corriente de entrada estable si permanecen conectados. No sumes de nuevo la lectura del capacitor a la corriente de placa. El TPS63020 se incluye automáticamente si la corriente se mide antes de su entrada; su consumo propio y pérdidas quedan mezclados con la carga regulada. Para identificar solo la corriente quiescente del convertidor, desconecta las cargas aguas abajo y mide según el datasheet y el montaje exacto; no extrapoles de lectura con la placa encendida. Reguladores integrados, LED de placa, USB-UART y sensores que no se hayan desconectado también contaminan la lectura de sueño.

El divisor siempre conectado se mide como rama si se puede abrir el cable de la rama sin cambiar otros nodos. Como no hay transistor de conmutación en la etapa física acordada, no midas ni informes una rama controlada por 2N2222/BC327. La resistencia pull-up de 10 kΩ solo tiene consumo cuando existe diferencia de voltaje entre sus terminales; en una línea alta y estable su corriente ideal tiende a cero, mientras que durante niveles bajos/pulsos consume. Identifica si esa resistencia es realmente la de datos DHT22 antes de usarla para la fila 22–23.

## Qué se verificó en software y qué falta

El repositorio incluye unit tests host para política de batería/sueño, perfil de sensores y ciclo de nodo, dispatch/protocolo y módulos del gateway; ninguno es una medición de corriente. Este trabajo no instaló dependencias, no ejecutó Proteus/GUI ni flasheó placas. Las pruebas host de política de batería/sueño, máquina de ciclo y perfiles 1/2/4 se compilaron y ejecutaron correctamente. El test host `radio_dispatch_test` compiló, pero Windows canceló su inicio; queda sin resultado de ejecución y no se reintentó. `idf.py` no está disponible en PATH de esta sesión, así que el build del banco ESP-IDF y las mediciones físicas quedan pendientes. Los proyectos de Circuito/Proteus no certifican el cableado físico de esta etapa.

La hoja informa además dos brechas que quedan documentadas aquí y no corregidas: los encabezados de la tabla de intervalos parecen invertidos; las columnas de intervalo de `Consumo real`/`Consumo est` permanecen fijas a 10 min aunque Configuración incluye 10/20/40/60 min. Según la política acordada: >50%→10 min; >25% y ≤50%→20; >10% y ≤25%→40; ≤10%→60. Exactamente 50→20, 25→40 y 10→60 min. También las fórmulas F4 de Nodo 1–4 referencian mal `Consumo ereal` y el rango de criterio está equivocado; es una brecha del Sheet, no del firmware. Ninguna fila se corrigió ni se rellenó.

## Lista de seguridad antes de una corrida

1. Confirma que placa, sensor, rail, polaridad, común y punto de inserción coinciden con el equipo físico; GPIO indicados por los proyectos son orientativos hasta contrastarlos con el montaje real.
2. Apaga, instala el multímetro en serie con jack/rango protegido, revisa el fusible y comprueba que no quede ninguna segunda alimentación por USB.
3. Arranca el banco con una sola carga habilitada; espera al estado que quieres medir y apunta la configuración, tensión, unidad/rango e instrumento.
4. Cambia el cableado de rama solo sin energía. No uses el modo amperímetro para buscar voltaje.
5. Al terminar, apaga antes de retirar el medidor y devuelve la punta roja al jack V/Ω.
6. Solo tras obtener duración/intervalo de medición verificables, prepara una propuesta de actualización de E/F; este trabajo no modifica el Google Sheet.


## Componentes de Nodo 1–4 sin fila propia de consumo estable

Me limito al inventario de las pestañas actuales `Nodo 1–4`; no tomo copias ocultas como componentes del montaje. Frente a las acciones de `Consumo real`/`Consumo est`, aparecen además batería LiFePO₄ 18650, porta-batería, capacitor cerámico de 0,1 µF, capacitor electrolítico de 10 µF e interruptor de 1 polo. No veo que falte una carga activa independiente de esa lista:

| Componente de Nodo 1–4 | ¿Agregar fila de consumo? | Por qué |
|---|---|---|
| Batería LiFePO₄ 18650 | No como carga. | Es la fuente que entrega la corriente al sistema. Mídela en serie con el conjunto y registra química/tensión; no sumes una corriente de batería como si fuera otro componente consumidor. |
| Porta-batería 18650 | No. | Es una conexión pasiva. Su resistencia de contacto puede producir caída de tensión, pero no es una carga independiente. |
| Capacitor cerámico 0,1 µF | No para consumo estable normal. | Su carga ocurre durante el arranque y su fuga queda incluida en la medición total del nodo. Si quieres caracterizar arranque, captura el transitorio del conjunto. |
| Capacitor electrolítico 10 µF | No para consumo estable normal. | Mismo criterio: corriente de carga transitoria y posible fuga pequeña, ambas incluidas en la corriente total mientras esté conectado. |
| Interruptor de 1 polo | No. | No consume como carga activa; debe conservarse en el mismo estado durante las corridas para que la comparación sea válida. |
| Resistencia pull-up de 10 kΩ | Ya está en `Consumo real` y `Consumo est`, filas 22–23. | No falta. Confirma que corresponde a la pull-up física del DHT22 antes de atribuirle su consumo. |

Los estados de ESP32, VEML7700, TPS63020, ADS1115, divisor de batería, DHT22 y SEN0193 ya tienen líneas en `Consumo real`/`Consumo est`. La corriente de espera del sensor debe medirse con el cableado real: si permanece alimentado, no asumas consumo cero solo porque el firmware no lo está leyendo. La lectura total del nodo ya incluye pasivos conectados y circuitería de la placa; no los sumes de nuevo.

Por tanto, con el criterio de consumo estable por componente, no recomiendo añadir filas para esos pasivos/fuente. Mantén nota de su presencia en la configuración física; mide el arranque como un transitorio del conjunto si quieres incluir su efecto energético. No se modifica el Sheet.

