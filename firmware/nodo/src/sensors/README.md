# Sensores del nodo

La lista de sensores no se deduce del número del nodo. Se configura cada tipo por separado en `idf.py menuconfig` → **Configuración y comunicación del nodo TECLA** → **Sensores conectados y pines**:

| Opción | Qué activa | Configuración inicial |
|---|---|---|
| `TECLA_NODE_SENSOR_DHT22` | Temperatura y humedad relativa | DHT22 DATA en GPIO4 |
| `TECLA_NODE_SENSOR_VEML7700` | Iluminancia | I²C: C3 SDA5/SCL6; ESP32-WROOM SDA32/SCL33; dirección `0x10` |
| `TECLA_NODE_SENSOR_SEN0193` | Cuatro entradas SEN0193 mediante ADS1115 | Mismo I²C; ADS1115 `0x48`; canales A0–A3 asignados por entrada |
| `TECLA_NODE_SEN0193_SAMPLE_COUNT` | Muestras por entrada tras descartar la conversión posterior al cambio del MUX | 5 por defecto; menú permite 3–16 |
| Indicio de conexión SEN0193 | Umbrales, histéresis, persistencia y pull-down declarado por canal | `PROBABLEMENTE_DESCONECTADO`, `PROBABLEMENTE_CONECTADO`, `AMBIGUO` o no determinado; solo en log local |
| Calibración SEN0193 A0–A3 | Referencias seca/mojada y validación de presencia individuales por canal físico | Sin calibrar o sin validar entrada vacía, no se publica medición de suelo |
| `TECLA_NODE_BATTERY_ADC_SAMPLE_COUNT` | Conversiones para el promedio del divisor de batería | 16 por defecto; menú permite 4–64 |

Las opciones DHT22, VEML7700 y SEN0193 son interruptores independientes. Por ejemplo, para la placa ESP32-C3 con DHT22, VEML7700 y divisor de batería: seleccione el target `esp32c3`, active DHT22 y VEML7700, deje SEN0193 apagado y configure el divisor en ADC1_CH0/GPIO0. El divisor de batería tiene su propio interruptor y sección ADC, y no es un sensor ambiental.

`TECLA_NODE_DHT22_GPIO`, los GPIO SDA/SCL, las direcciones I²C y los canales A0–A3 se pueden ajustar en ese menú. Para el ESP32-WROOM de esta prueba el valor inicial es SDA32/SCL33. Cambie los valores solo para que coincidan con el cableado físico. El DHT22 necesita un GPIO bidireccional; en ESP32-WROOM no use GPIO34–GPIO39. GPIO6–GPIO11 de WROOM están reservados por la memoria flash.

El ADS1115 usa entradas A0–A3, no pines GPIO del ESP32. A cada una de las cuatro entradas SEN0193 se le puede asignar un canal distinto; el código rechaza asignaciones repetidas durante la compilación. La dirección predeterminada `0x48` corresponde a ADDR conectado a GND. Las capacidades del firmware solo indican lo que el build puede leer; no demuestran que una sonda esté instalada o conectada.

Cada sonda habilitada conserva una lectura de humedad estimada: manda porcentaje con salud `FUNCIONANDO` solo cuando tiene calibración seca/mojada, presencia validada, señal estable y valor dentro de rango. Si el ADS1115 sí produjo una conversión pero el porcentaje no es válido, el nodo manda dos entradas asociadas a ese canal: la humedad con su estado y `-1` (marcador que no es porcentaje), más el voltaje mediano como `diagnostico_mV`. El gateway muestra ese voltaje en **Diagnóstico local de sensores** y lo conserva solo en RAM; el puente lo excluye del POST productivo a la API. Una entrada baja persistente se marca `DESCONECTADO` solo si están declarados el pull-down y la separación entre entrada vacía y sonda. Un fallo ADS/I²C se marca `ERROR`; si no hubo conversiones válidas, no existe un mV que enviar. Nunca se recorta una humedad a 0 o 100 %. La escala es propia de cada sonda, no es humedad absoluta ni debe usarse para riego sin cotejo con el sustrato real. DFRobot describe los puntos de calibración en su [guía de calibración SEN0193](https://wiki.dfrobot.com/sen0193/docs/18037).

La detección usa umbrales configurables y solo genera un indicio si ese canal declara un pull-down externo de 47 kΩ. El perfil de banco del Nodo 4 fija señal baja hasta 100 mV y señal analógica desde 800 mV; entre ambos queda `AMBIGUO`. El corte de 800 mV deja margen respecto a la entrada vacía histórica (~599 mV) y a la sonda mojada observada (≥925 mV), pero hay que volver a confirmarlo con las cuatro resistencias instaladas. Dos ciclos consecutivos y 50 mV de histéresis evitan cambios por una sola lectura. El log muestra `PROBABLEMENTE_DESCONECTADO` o `PROBABLEMENTE_CONECTADO`; es una inferencia eléctrica, no una prueba de calidad ni estado metrológico del sensor. Sin pull-down declarado, la conexión queda no determinada. Los errores I²C y fuera de rango se informan aparte.

El estado `FUNCIONANDO` del porcentaje indica que el canal pasó las validaciones eléctricas y de calibración configuradas; no certifica por sí solo la precisión agronómica. El estado físico se transporta separado de la humedad mediante `sensor_health`: una entrada baja persistente puede marcar `DESCONECTADO`; un canal ambiguo, sin calibrar o sin presencia confirmada queda `LECTURA_INVALIDA`. El porcentaje no válido y su mV complementario se ven localmente; solo porcentajes `FUNCIONANDO` se convierten en datos productivos.

El pull-down externo de 47 kΩ va entre AIN y GND común, en paralelo con AOUT; no va en serie ni a 3.3 V. El perfil de banco marca A0–A3 como instalados porque ese es el cableado final previsto; cada opción solo declara la instalación y no verifica el resistor. Con las resistencias ya montadas, compare cada entrada vacía y cada sonda seca/mojada en su canal. Si las bandas se solapan o el resistor altera demasiado la salida, deje ese canal como ambiguo y no invente un umbral definitivo; el cambio mínimo sería un circuito independiente de presencia/excitación.

## Lectura y límites

- DHT22: una lectura por ciclo. No se promedian varias lecturas seguidas; respete más de 2 s entre consultas.
- VEML7700: integración configurada de 100 ms; el lector espera 120 ms antes de leer.
- SEN0193/ADS1115: después de un cambio de MUX se descarta una conversión; luego se toman cinco muestras por canal (ajustable entre 3 y 16) y se calcula mediana y rango. Cada log contiene `cycle`, canal, cuentas crudas, mediana, rango, estado eléctrico, candidato, persistencia y motivo. Superar la alimentación configurada se informa como fuera de rango, separado de los errores I²C. Ni la mediana ni el estado eléctrico prueban conexión física.
- Divisor de batería: usa ADC1; el menú configura el canal y muestra su GPIO correspondiente por target. Por defecto promedia 16 conversiones, ajustables entre 4 y 64, dentro del despertar actual. El heartbeat manda `battery_millivolts` aunque el porcentaje no se pueda estimar, y el gateway lo muestra en la columna Batería. Es el voltaje reconstruido del divisor; `UINT16_MAX`/nulo significa que no hubo una muestra ADC utilizable. No acumula conversiones entre ciclos.

La selección crea una máscara de capacidades compiladas que limita lo que manifiesto y configuración pueden activar. No inventa un sensor instalado ni su asignación SQL. En radio, el nodo anuncia solo las capacidades habilitadas en ese build. La prueba física parcial del 7 de diciembre verificó lecturas del ADS1115 en A0–A3 y que solo A3 produjera una medición porcentual aceptada; no probó DHT22 ni VEML7700. Consulte [Resultados/Nodo4 SEN0193](../../../../Pruebas/Resultados/Nodo4_SEN0193_2026-12-07.md).
