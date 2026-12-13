# Promedios ambientales locales del gateway

## Alcance

El gateway calcula una vista derivada en RAM. No modifica ni elimina el frame recibido, no crea una trama de promedio para ESP-NOW y no envía promedios al servidor. La API central continúa recibiendo lecturas individuales; su `lecturas` conserva una fila por muestra aceptada y su deduplicación es independiente.

El nodo toma una medición por ciclo de lectura y no guarda ventanas en NVS. El cálculo del gateway no reduce el número de despertares, consultas al sensor ni transmisiones del nodo.

## Sensores incluidos

| Código de medición v3 | Fuente actual | Política |
|---|---|---|
| 1 Temperatura | DHT22 | Se agrega una muestra por ciclo cuando el modo del nodo es OPERATIVO, el nodo marca el sensor FUNCIONANDO y el valor es finito. |
| 2 Humedad relativa | DHT22 | Misma muestra/ciclo; no se hacen cinco consultas consecutivas. |
| 7 Iluminancia | VEML7700 | Se conserva la integración existente de 100 ms y espera de 120 ms; una lectura por ciclo. |
| 8 Voltaje diagnóstico (mV) | ADS1115 con cuatro entradas SEN0193 | Excluido del promedio ambiental. Solo aparece en diagnóstico local; no se convierte a porcentaje sin calibración de suelo. |

El perfil activo documentado incluye DHT22, VEML7700 y SEN0193 como diagnóstico local en mV. RSSI, estado del nodo, estado administrativo del sensor, salud y voltaje diagnóstico no son códigos de promedio ambiental.

## Regla

- Serie: `firmware_node_id + slot_code + measurement_code + manifest_revision + assignment_revision`. El nodo actual aún no informa hashes aplicados; al aplicar un manifiesto distinto, el gateway vacía la caché de promedio para no mezclar asignaciones anteriores. El conteo/hash de serie del frame aún depende de que el nodo implemente MANIFEST_ACK y el siguiente heartbeat.
- Dedupe de frame: `firmware_node_id + boot_id + seq`; si la identidad se repite con bytes iguales, no aumenta el conteo; si cambia el contenido, se rechaza como conflicto.
- Retención móvil: `menuconfig` configura cuántas cadencias anunciadas conserva cada muestra (por defecto cinco; rango 1–24), medido con el reloj monotónico del gateway. No hay una espera fija de cinco horas ni se inventa una hora UTC. La duración depende del intervalo informado por cada nodo.
- Disponibilidad y recorte: el promedio aparece con cualquier muestra válida. `menuconfig` configura el mínimo para recortar extremos (por defecto tres): con menos muestras usa todas; desde ese mínimo excluye una mínima y una máxima, y promedia las restantes. `sample_count` cuenta las muestras retenidas; `sample_count_used` y `sample_count_excluded` indican cuántas entran al cálculo y cuántas se recortaron. `target_reached` indica que se llenó la ventana elegida, pero no retrasa ni bloquea el promedio.
- Retención por serie: `menuconfig` configura entre 3 y 5 muestras válidas recientes (por defecto 5). El límite RAM global se reserva para el máximo: 1 280 valores (256 series × 5) y 512 identidades recientes de frame. Si la tabla de valores se llena, expulsa el valor más antiguo; si todas las series están ocupadas, descarta la nueva serie y contabiliza `dropped_series`. El JSON local expone contadores de duplicados, conflictos y expulsiones.
- Expiración: cada muestra vence al cumplir el número configurado de cadencias del nodo. Si quedan otras muestras, el promedio se recalcula con ellas y aplica el recorte que permita el conteo; sin muestras, la serie desaparece.
- Reinicio del gateway: se pierden muestras y deduplicación en RAM. No hay recuperación de promedios desde NVS.
- Aceptación ambiental: además de decodificar correctamente la trama, requiere `effective_mode=OPERATIVO`, `sensor_health=FUNCIONANDO`, valor finito y coincidencia con un sensor asignado como OPERATIVO en el manifiesto vigente. Si aún no hay manifiesto, usa solo las capacidades declaradas por el firmware. Esto no acredita exactitud, cableado, rango de fabricante ni calibración física.

## Superficie local

- `GET /api/averages`: declara `kind=gateway_ram_trimmed_mean`, `window_policy=reported_sample_intervals`, los valores efectivos `target_sample_count`, `max_samples_per_series`, `trim_extremes_min_samples` y `retention_cadences`, cantidad recibida/usada/excluida, `ready`, `target_reached`, `mean`, edades monotónicas y prefijos de hashes de asignación.
- `/`: muestra nodo, slot, medición, promedio, cantidad usada/recibida y extremos excluidos. La explicación de ventana, mínimo de recorte y caducidad se carga desde la configuración activa del gateway. Con menos muestras que el mínimo, usa todas; al alcanzar ese mínimo, excluye una menor y una mayor. La página indica que es RAM temporal y que no se envía al servidor.
- El feature del promedio recibe frames v3 con ID+MAC vinculados. Si la FIFO raw central RAM está llena, el gateway NACKea el envío para no afirmar que guardó esa copia; de todas formas puede incorporar el frame a la caché de diagnóstico local y la página muestra `LECTURA_RECIBIDA_PERO_COLA_LLENA`. Dedupe local evita que el reintento agregue dos veces la misma medición. La opción v3 sigue detrás de Kconfig y desactivada por defecto.

## Impacto de API, base y UI central

No se cambia el protocolo v3: cada lectura del nodo conserva su valor y su identidad original. No se altera el esquema SQL ni se almacena una fila agregada. `POST /api/lecturas` mantiene su contrato de lecturas individuales y deduplicación. `GET /api/lecturas/promedio` es otra vista derivada de 60 minutos calculada por SQL sobre filas crudas; no equivale al promedio RAM del gateway, cuya duración depende de la cadencia del nodo y del valor configurado en `menuconfig`. Actualmente el grupo central `global` mezcla nodos/sensores. La UI central y las gráficas continúan usando lecturas centrales; el promedio de esta especificación se ve solamente en la página local.

## Costo de medición

No se añaden conversiones al nodo ni ráfagas de muestras. DHT22 sigue consultándose una vez por ciclo y siempre debe respetar más de 2 s entre consultas si en el futuro se añade otro ciclo de lectura. VEML7700 conserva una conversión con la integración y espera actuales. El gateway necesita RAM y cálculo aritmético al recibir tramas; no añade transmisiones ni cambia la frecuencia de sueño.

## Verificación y pendientes

Las pruebas host del módulo cubren media parcial desde 1 y 2 muestras, recorte de una mínima y una máxima desde 3, retención derivada de la cadencia de cada muestra, límite de cinco muestras recientes, duplicado/conflicto, modo/health inválido, capacidad hasta 10 nodos/240 series, reinicio, filtrado por asignación y frame original sin modificar. La prueba C host con GCC C11 estricto no valida ESP-IDF ni hardware. La FIFO raw tiene 64 frames RAM y puede llenarse; ante saturación retira la lectura pendiente más antigua (preserva la que ya se está enviando), incrementa el contador y acepta la nueva. No hay almacenamiento persistente de esa cola. Por tanto continúa siendo una pieza experimental, no un flujo radio→API validado en placa.
