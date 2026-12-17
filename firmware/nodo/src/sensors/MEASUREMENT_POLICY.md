# Política de medición y energía

## Estado observado del firmware activo

El `src/CMakeLists.txt` activo compila `app/app_main.c` y siempre enlaza `comun/operacion/ciclo_nodo.c`. Cuando `CONFIG_TECLA_NODE_ESPNOW_ENABLE=y`, también compila el adaptador ESP-NOW v3. En esa configuración, `app_main` abre un rendezvous, mide una vez si el gateway lo solicita y espera el ACK de aplicación del frame. Si además está habilitado `CONFIG_TECLA_NODE_TIMER_DEEP_SLEEP`, arma un despertar por temporizador y entra en deep sleep al cerrar el ciclo. Sin v3, hace una lectura local y retorna sin radio ni sueño temporizado. `app_main-DESKTOP-BS27THB.c` no es compilado y no sirve como evidencia del comportamiento activo.

Los sensores se habilitan de forma independiente en `idf.py menuconfig`; el ID de nodo no selecciona una combinación. DHT22 usa el driver `dht`. VEML7700 se configura para integración de 100 ms y el lector espera 120 ms. SEN0193 habilita cuatro entradas asignables a canales ADS1115. Después de cambiar el MUX se descarta la primera conversión; luego toma cinco muestras por canal (ajustable entre 3 y 16) y calcula mediana y rango. Si la conversión es válida pero no se puede aceptar el porcentaje, la telemetría lleva el estado de humedad y una medición diagnóstica mV separada; el gateway conserva ambos diagnósticos localmente y excluye los mV de la API productiva. Solo se publica el porcentaje cuando pasan calibración, presencia y estabilidad por canal.

El porcentaje requiere referencias seca/mojada individuales y la confirmación por canal de presencia durante la calibración. Además, el indicio de conexión debe estar estable. Si el canal se clasifica como probablemente desconectado o ambiguo, no se publica porcentaje. El gateway recibe el mV como diagnóstico local y el indicio eléctrico detallado sigue disponible en el monitor serial; ninguno se trata como porcentaje ni se manda como lectura productiva a la API.

Una lectura por debajo del extremo mojado calibrado se rechaza. Sobre el extremo seco se admite solo el margen configurable `CONFIG_TECLA_NODE_SEN0193_DRY_MARGIN_MILLIVOLTS` (150 mV por defecto); dentro de esa banda se publica 0 %, conservando intacta la referencia seca. Por encima del margen se rechaza. Esto evita que una entrada vacía cercana a 0.6 V se publique como suelo saturado; el margen no declara que una sonda esté conectada. Si cambia la sonda, el cableado, la alimentación o el pull-down, hay que revisar la calibración del canal.

El firmware conserva capacidades estáticas para anunciar qué entradas puede leer; eso no indica presencia física. Con un pull-down de 47 kΩ declarado por canal, la clase eléctrica estable se presenta como indicio: `PROBABLEMENTE_DESCONECTADO` en la banda baja, `PROBABLEMENTE_CONECTADO` sobre el umbral de señal o `AMBIGUO` entre ambos. Sin pull-down, la conexión queda no determinada. Se requieren dos ciclos por defecto y se aplica histéresis de 50 mV. Los umbrales son configurables y dependen del cableado y de las sondas; el indicio no valida la precisión ni el estado del sensor.

### Valores experimentales del DevKit del Nodo 4 (7-dic-2026)

Las lecturas reportadas fueron: entrada vacía con pull-down por debajo de 50 mV (una muestra observada fue ~0.5 mV); otra entrada sin pull-down efectivo rondó 599 mV, sin correspondencia de canal confirmada; sonda A0 entre 925 mV (mojada) y 2584–2596 mV (seca) con pull-down; sonda A3 entre 972–982 mV (mojada) y 2718 mV (seca) sin pull-down. El perfil usa 100 mV como límite bajo y 800 mV como señal analógica probable: 599 mV queda ambiguo. El estado vacío <50 mV se toma del resultado reportado por el usuario; la repetición canal por canal con las cuatro resistencias finales sigue siendo necesaria para despliegue.

El perfil y Kconfig precargan A0 seco/mojado = 2596/925 mV y A3 = 2718/977 mV; A1/A2 quedan sin calibrar. A0 queda con presencia validada según las lecturas vacías (<50 mV) y de sonda reportadas. A3 conserva sus valores históricos como punto editable, pero su casilla de validación queda apagada porque se midió sin pull-down. El último ciclo dio A0≈2718 mV, por encima del extremo seco guardado (2596 mV), así que el firmware lo rechaza como humedad; ajusta ese extremo solo si 2718 mV se confirma como referencia seca final. A3≈2714.7 mV se encontró dentro de 2718/977 y produjo ≈0.19 % en aquella prueba. Esto no demuestra que los valores permanezcan iguales al instalar 47 kΩ en cada canal.

El perfil es parcial: ajusta sensores, pines y referencias de banco, y declara pull-down de 47 kΩ en A0–A3. Precarga A0=2596/925 mV, pero su validación de presencia queda desactivada hasta repetir la comparación de entrada vacía y sonda conectada con el pull-down final. A1/A2 siguen sin calibración. A3=2718/977 mV aparece como referencia editable; se midió sin pull-down y su validación de presencia también queda desactivada. El perfil no configura radio, identidad, batería ni cadencia; compruebe el cableado antes de usarlo.

## Validación local por tipo

`sensor_validation.c` aplica:

- Temperatura: valor finito entre −40 y 80 °C.
- Humedad relativa: valor finito entre 0 y 100 %.
- Humedad estimada del suelo SEN0193: valor finito entre 0 y 100 % solo si hay dos referencias individuales válidas para el canal. El rango no certifica que la escala represente humedad real.
- Luz VEML7700: valor finito no negativo. No se fija máximo sin considerar ganancia, integración y saturación de la configuración del sensor.
- Voltaje diagnóstico ADS1115: valor finito no negativo, menor que la alimentación configurada del chip. Estar dentro de rango solo confirma una conversión numérica válida, no una sonda conectada.

Estas comprobaciones detectan `NaN`, infinito y valores claramente inválidos; no convierten unidades, no compensan offset y no sustituyen calibración de instalación. El manifiesto/API v1 todavía no lleva rangos por tipo de dato, por lo que no se confunde este filtro local con validación central.

## Selección del método de muestreo

| Método | Robustez | Costo y retardo | Uso aquí |
|---|---|---|---|
| Una conversión | No elimina un valor atípico aislado; conserva cambios rápidos. | Menor número de transacciones y menor latencia/energía de adquisición. | DHT22: una transacción por ciclo. VEML7700: una conversión tras integrar 100 ms. |
| Mediana y rango | La mediana resiste muestras extremas; el rango hace visible la dispersión. | Cada conversión agrega transacciones y latencia; la cantidad se limita desde `menuconfig`. | SEN0193/ADS1115: se descarta una conversión después de cambiar el MUX y se resumen 5 muestras por canal; ajustable entre 3 y 16. |

El valor predeterminado para SEN0193 es N=5 y puede cambiarse en `menuconfig`. La mediana resume las muestras del ciclo; el gateway conserva su propio procesamiento de informes de ciclos diferentes. Las muestras crudas se registran por canal para revisar cambios y dispersión. Las pruebas con datos sintéticos no representan ruido ni precisión física.

## Lectura de batería, cadencia e ingreso a sueño

### 1. Regla de intervalo solicitada

El gateway aplica esta tabla al porcentaje informado por el nodo:

| Porcentaje válido | Intervalo de muestreo base |
|---:|---:|
| `>50%` | 600 s (10 min) |
| `>25%` y `<=50%` | 1200 s (20 min) |
| `>10%` y `<=25%` | 2400 s (40 min) |
| `0..10%` | 3600 s (60 min) |

Los límites son exactos: 50→20 min, 25→40 min y 10→60 min. Porcentaje ausente o inválido no inventa un valor: conserva la cadencia del manifiesto.

### 2. Fuente y estimación

El firmware activo lee el divisor con ADC1 en cada arranque/despertar, calibra y promedia 16 conversiones cortas por defecto (configurable entre 4 y 64) dentro del mismo ciclo. Reconstruye el voltaje de la celda con la relación del divisor y aplica una interpolación lineal configurable. No guarda mediciones en NVS ni acumula muestras al cruzar el sueño profundo.

Valores iniciales configurables: R1/top = 220 kΩ entre positivo de la celda y el punto medio; R2/bottom = 100 kΩ entre punto medio y GND; 2500 mV se toma como 0% y 3650 mV como 100%. El pin predeterminado es GPIO0/ADC1_CH0 en ESP32-C3 SuperMini y GPIO34/ADC1_CH6 en ESP32-WROOM-32. Si el cable del punto medio llega a otro GPIO, se debe cambiar el canal ADC1 en `menuconfig`. No conectar el divisor a la salida regulada de 3.3/5 V: el positivo de R1 debe medir la celda antes del regulador. El divisor permanece conectado y su corriente no se apaga por software.

Para reducir ruido en la entrada ADC, Espressif recomienda un capacitor cerámico de 0.1 µF entre el punto medio y GND, colocado cerca del pin ADC ([guía para ESP32-C3](https://docs.espressif.com/projects/esp-hardware-design-guidelines/en/latest/esp32c3/schematic-checklist.html), [guía para ESP32](https://docs.espressif.com/projects/esp-hardware-design-guidelines/en/latest/esp32/schematic-checklist.html)). El capacitor no reemplaza las resistencias ni desconecta el consumo del divisor. Confirma que esté instalado; luego compara varias lecturas contra multímetro antes de usar el porcentaje para cadencias.

La celda LiFePO₄ tiene una curva de voltaje relativamente plana: este porcentaje es una aproximación operativa, no estado de carga calibrado. Debe contrastarse con el multímetro en baterías cargadas y descargadas y puede requerir ajustar los extremos `TECLA_NODE_BATTERY_EMPTY_MV` y `TECLA_NODE_BATTERY_FULL_MV`. Si falta la calibración eFuse, falla ADC o la lectura no es válida, el porcentaje queda desconocido y no cambia las cadencias. Aún no hay detección de alimentación por USB/cable.

### 3. Conexión al ciclo activo

`firmware/comun/operacion/ciclo_nodo.c` define una máquina de estados C pura host-testable: rendezvous de gestión con evento de cierre/timeout, muestreo solo en modo de nodo operativo, envío, espera de ACK de aplicación correlacionado por boot/seq, backoff y número acotado de reintentos, y decisión de sueño autorizada/denegada. Callback MAC exitoso no cierra la espera. Callback/timeout de intento viejo se ignora. `SAMPLE_READY` copia el frame serializado a un buffer RAM de hasta 250 bytes; cada reintento debe enviar ese mismo buffer con el mismo boot/seq. No serializa ni persiste el frame en NVS.

La máquina distingue modo administrativo **del nodo**: mantenimiento e inactivo omiten muestreo productivo y aún pasan por rendezvous. No modela el estado de mantenimiento **del sensor** ni su lectura diagnóstica local-only. El gateway implementa ese filtro y una caché RAM por separado; no debe confundirse con el estado administrativo del nodo. Al negar deep sleep, el módulo solicita armar una espera de gestión acotada. El llamador debe proveer un deadline finito y el siguiente rendezvous; el módulo puro no mantiene radio ni temporizadores por sí mismo.

La máquina se incluye en el CMake activo y el adaptador de radio la usa para correlacionar envío y confirmación. `app_main.c` conecta el cierre del ciclo con el sueño temporizado cuando están activas `CONFIG_TECLA_NODE_ESPNOW_ENABLE` y `CONFIG_TECLA_NODE_TIMER_DEEP_SLEEP`. El nodo no selecciona una cadencia por batería: envía su medición de batería en el heartbeat y obedece `next_wake_interval_s` de la respuesta del gateway. Cada respuesta válida se guarda en NVS, asociada al `firmware_node_id`. Si aún no tiene una cadencia guardada, usa el respaldo inicial de `CONFIG_TECLA_NODE_GATEWAY_WAKE_INITIAL_SECONDS` (30 s en los perfiles vigentes); tras perder comunicación, conserva la última cadencia persistida. La variación anti-colisión se suma al intervalo del gateway solo con sueño temporizado; el valor predeterminado y los perfiles instalables actuales son 0 s, para que la cadencia efectiva coincida con la instrucción. El gateway aplica la política de batería y modo, y solo solicita muestreos autorizados por el manifiesto. Al despertar, la aplicación reinicia y recupera identidad/configuración desde NVS; las lecturas ADC no se acumulan entre ciclos.

La cadencia por porcentaje está conectada al gateway y al heartbeat del nodo. No hace falta reunir cinco lecturas ambientales para decidirla: la batería se informa en cada despertar. Esto no demuestra precisión, autonomía ni ahorro real; radio y sueño aún requieren validación en placa y el divisor debe corresponder al pin seleccionado.

### 4. Evidencia y riesgo

Los tests host deben ejercitar fronteras, valores ausentes/invalidos, reconstrucción del voltaje del divisor, interpolación y cadencias operativa/inactiva. No sustituyen build ESP-IDF ni medición física. No se inventó histéresis: si el porcentaje fluctúa alrededor de 50/25/10%, puede alternar la cadencia entre ciclos; observar los valores primero y ajustar solo con lecturas medidas.

Para confiar en la autonomía aún hacen falta verificar química/número de celdas, pin real del divisor, relación con resistencias medidas, curva bajo carga, lectura comparada con multímetro, corrientes del regulador/radio/arranque/sensores y temperatura. Tampoco se ha validado recuperación de gestión/ACK ni consumo en placa.

## Fases pendientes

1. Confirmar en cada placa que el punto medio del divisor llega al canal ADC1 seleccionado; verificar los mV estimados contra multímetro.
2. Ajustar los extremos de voltaje para la celda usada y observar estabilidad alrededor de 50/25/10%; por ahora no hay histéresis ni una orden de apagado por batería baja.
3. Probar en placa el rendezvous, respuesta de gestión, cadencia y deep sleep; después medir consumo/autonomía por estado.
4. Sensor en mantenimiento con caché local-only requiere coordinación con el buffer/página del gateway.
5. Confirmar en A0–A3 las cuatro resistencias de 47 kΩ; medir entrada vacía y cada sonda seca/mojada en su canal. Verificar que la banda vacía quede bajo 100 mV y que la sonda mojada se mantenga por encima del umbral configurado (800 mV en el perfil de Nodo 4). Si no hay separación clara, dejar `AMBIGUO`; recalibrar cada canal tras fijar el cableado.

No se implementa OTA ni se cambian particiones en esta fase.

## Prueba física del Nodo 4, 2026-12-07

La imagen de prueba usa ESP32-WROOM DevKit V1, ADS1115 a 0x48, SDA GPIO32/SCL GPIO33, cinco conversiones por canal y descarte tras cambiar el MUX. Solo están habilitados SEN0193 y batería; DHT22 y VEML7700 están deshabilitados. El nodo permanece despierto y atiende ciclos de 30 s.

La configuración de prueba precarga A0 seco/mojado = 2596/925 mV y A3 = 2718/977 mV. En ciclos repetidos A0 midió cerca de 2718 mV, por encima de su referencia seca, y fue rechazado como `above_calibrated_dry_endpoint`. A1 midió cerca de 0.5 mV y A2 cerca de 599 mV; no tienen calibración, así que tampoco publican humedad. A3 midió cerca de 2714.6–2714.8 mV y publicó alrededor de 0.19 % en la configuración de prueba anterior. El nodo preparó una lectura y recibió ACK del gateway en secuencias 2–4; el ACK confirma recepción local en el buffer volátil, no la subida a la API. En el perfil actual, las referencias numéricas son editables pero la validación de presencia empieza desactivada hasta confirmar los rangos con el pull-down definitivo de 47 kΩ.

### Margen seco de A0, 2026-12-08

Para A0 se conserva la referencia seca/mojada medida de 2596/925 mV. Se añade un margen superior de 150 mV: hasta 2746 mV se acepta la lectura y se limita a 0 %; por encima se mantiene `LECTURA_INVALIDA`. El valor observado de 2718 mV queda dentro del margen. Esto aborda la variación alta observada sin desplazar la calibración y sin convertir lecturas bajas de entrada vacía en humedad.

## Clasificación de presencia añadida al código

El firmware ahora imprime `connection_hint` por canal. Con el pull-down de 47 kΩ declarado, requiere dos ciclos estables y clasifica ≤100 mV como `PROBABLEMENTE_DESCONECTADO`, ≥800 mV como `PROBABLEMENTE_CONECTADO` y el intervalo intermedio como `AMBIGUO`. Este umbral de 800 mV pertenece al perfil de banco del Nodo 4; no es universal. Si el resistor no está realmente instalado, el estado puede ser incorrecto. La clasificación no se manda al gateway ni reemplaza la comparación vacía/conectada de cada canal ni su calibración. El build externo para ESP32-WROOM compiló con ESP-IDF 5.5.2; no se flasheó y falta repetir la comprobación física con las cuatro resistencias instaladas.

Cuando la conversión ADS1115 es numérica pero no se puede validar el porcentaje, el nodo transmite también la mediana en mV como lectura diagnóstica separada. El gateway la conserva en su caché local de RAM y la presenta en **Diagnóstico local de sensores**; el puente la excluye de la API productiva. Si falla I²C o no se obtuvo una conversión válida, el nodo conserva el estado `ERROR`, pero no inventa un voltaje.

La batería ya tiene una ruta equivalente: cada heartbeat lleva `battery_millivolts` separado de `battery_percent`. Cuando hay voltaje medible pero no se puede estimar porcentaje, se conserva el mV y se deja el porcentaje desconocido; solo un fallo que impida obtener una muestra produce `UINT16_MAX`/nulo. El valor es el voltaje reconstruido después del divisor, no el mV del pin ADC. Por ejemplo, 454 mV nunca se convierte en 0 % por sí solo.

El build externo declara pull-down de 47 kΩ en A0–A3 según el perfil previsto; falta confirmar su instalación efectiva y revalidar presencia/calibración con ese montaje. A3 necesita calibración final porque las referencias precargadas vienen de una prueba sin pull-down.


## Perfil universal provisional A0-A3 (12-dic-2026)

Por solicitud del usuario, los cuatro canales SEN0193 del Nodo 4 usan por ahora los mismos valores que A0: seco=2596 mV y mojado=925 mV. Los cuatro pull-down de 47 kOhm y las cuatro casillas de validación de presencia quedan habilitados en Kconfig, sdkconfig.node4 y los presets del nodo. Cada ajuste continúa siendo independiente y editable en menuconfig para permitir calibración por canal más adelante. Este perfil sustituye como configuración activa las referencias parciales descritas en las notas anteriores; aquellas mediciones se conservan como historial.

Es una configuración universal provisional, no prueba que las cuatro sondas tengan curvas idénticas ni que los resistores estén físicamente instalados. El usuario informó que actualmente no hay pull-down físicos montados: hasta instalar uno de 47 kOhm entre cada AIN y GND común, la indicación de presencia/desconexión no debe tomarse como confirmación eléctrica. La lectura previa cercana a 8 mV en A2 queda fuera del intervalo de humedad 925–2596 mV y debe seguir resultando inválida/sin porcentaje; antes de llamarla desconectada hay que repetirla con el resistor previsto y revisar AOUT/cableado.
