# Nodo 4: telemetría, modos y confirmaciones — 13 de diciembre de 2026

## Estado físico observado

Se leyó el panel local del C5 en `http://192.168.4.1/` y la página pública de Monitorin. El C5 tenía tres nodos en su registro y Router conectado en canal 11. Nodo 4 reportó en el arranque actual, está operativo y el gateway espera su lectura cada 30 s.

En la observación más reciente del panel local:

| Canal | Lectura recibida por el C5 | Salud reportada |
|---|---:|---|
| ADS A0 | 0.00 % | Funcionando |
| ADS A1 | 3247.25 mV de diagnóstico | Lectura inválida |
| ADS A2 | 9.38 mV de diagnóstico | Desconectado |
| ADS A3 | 61.83 % | Funcionando |

El gateway muestra RSSI −50 dBm. La batería reporta 454 mV y no tiene porcentaje válido. El promedio local tenía tres muestras recientes de A0 y tres de A3. Esto confirma que el C5 recibe telemetría de Nodo 4; no certifica la calibración metrológica del porcentaje.

La página central confirmó A0 y A3 en sus lecturas actuales. A1 y A2 conservaban valores históricos de fechas anteriores, por lo que no se contaron como datos nuevos. La página central estaba sin sesión administrativa.

## Qué significa cada confirmación

El código contiene dos confirmaciones distintas para el flujo de configuración por manifiesto:

1. **C5 → API:** el gateway consulta `/api/gateway/v1/manifest`, guarda y activa su copia local, y después envía el par de revisiones a `/api/gateway/v1/manifest/ack`. Ese acuse significa que el C5 recibió y activó localmente esa revisión; no significa que Nodo 4 ya la aplicó.
2. **Nodo → C5 → API:** el C5 entrega el manifiesto al nodo por ESP-NOW. El firmware del nodo lo persiste y devuelve `MANIFEST_ACK`; el C5 correlaciona ese acuse. Luego el nodo anuncia las revisiones aplicadas en su heartbeat y el C5 las reenvía a la API. El estado por nodo pasa a `CURRENT` cuando esos hashes coinciden con los deseados.

El endpoint `/api/gateway/v1/manifest/ack` ya está implementado en `origin/test`, commit `f266c925` ("Plataforma: confirmar recepción del manifiesto del gateway"):

- valida que los hashes sean SHA-256 y que aún coincidan con el manifiesto vigente;
- registra el último acuse del gateway en `gateway_manifest_receipt`;
- rechaza con HTTP 409 un acuse obsoleto;
- expone en el endpoint administrativo `gateway_manifest_receipt.sync_status` los estados `UNKNOWN`, `CURRENT` y `OUT_OF_DATE`;
- la página administrativa de gateways ahora separa “Recepción del gateway” de “el nodo reporta las revisiones actuales”.

La implementación separa el acuse del gateway de las revisiones que después reporta cada nodo. El acuse C5→API significa que el gateway descargó, persistió y activó el manifiesto; el estado del nodo solo cambia a vigente cuando este confirma por ESP-NOW y luego informa las revisiones aplicadas en su heartbeat. Las pruebas locales contra una base MySQL descartable pasaron, pero **no se verificó el despliegue en Railway ni un HTTP 200 real del C5 en producción**. La rama remota `test` contiene el código; eso no demuestra que ya esté publicado.

La ruta de órdenes `POST /api/gateway/commands` sigue deshabilitando comandos de configuración. Los cambios administrativos guardados en el inventario actualizan el manifiesto deseado que el C5 consulta; no generan una orden inmediata de la cola histórica. La entrega ocurre cuando el gateway sincroniza y el nodo vuelve a comunicarse. La interfaz también avisa que guardar el estado del sensor no es una confirmación de que el nodo lo haya aplicado.

## Pruebas simuladas ejecutadas

- `manifest_sync_flow_test.c`, compilado con GCC C11 y `-Wall -Wextra -Werror`: **PASS**. Comprueba hashes/revisiones, validación, persistencia y aplicación de manifiesto, ACK del nodo y solicitud de gestión posterior.
- `manifest_config_state_test.c`: **PASS**. Comprueba los modos operativo, mantenimiento e inactivo y máscaras de sensores.
- `command_config_state_test.c`: **PASS**. Comprueba validación/correlación de configuración y estados de aplicación/rechazo.
- Pruebas backend Node de ACK, vencimientos y hashes de manifiesto: **11/11 PASS**.
- Prueba API + MySQL del endpoint: **1/1 PASS** en una base temporal descartable; verificó hash inválido → 400, revisión vieja → 409, acuse vigente persistido, cambio posterior → `OUT_OF_DATE` y nuevo acuse → `CURRENT`. La base preexistente de pruebas no se modificó.
- Pruebas de la interfaz administrativa de gateways: **16/16 PASS**, incluida la presentación separada del acuse del C5 y el estado reportado por nodo.

Los tests de host validan contratos y lógica. No emulan una transacción real de producción, la radio ESP-NOW, el almacenamiento físico NVS ni una respuesta real de Railway.

## Pruebas físicas pendientes

No se cambió el estado de Nodo 4 ni de sus sensores; no se reinició, flasheó ni puso en sueño profundo. El nodo sigue operativo y despierto para mantener la prueba disponible.

Quedan sin comprobar físicamente los cambios de nodo completo y de sensores a `INACTIVO` y `EN MANTENIMIENTO`, los ACK de Nodo 4 y la visualización del resultado en Monitorin. No se ejecutaron porque el control central mostraba “Iniciar sesión”; leer la página pública no da una sesión para guardar cambios. La sección “Control automático” muestra **cero actuadores asignados**, así que tampoco hay todavía un actuador de bomba registrado para probar.

El trabajo del actuador modular de riego se abrió en el chat separado **“Actuador de riego modular — Nodo 4”**. Mantener la salida deshabilitada hasta identificar un driver/etapa de potencia segura; no conectar una bomba directamente a un GPIO.

## Resumen verificable

- **En vivo:** Nodo 4 → C5; A0 y A3 con porcentajes nuevos; intervalo esperado 30 s.
- **En la página central:** telemetría actual de A0/A3 visible; datos de A1/A2 son históricos.
- **Simulado:** protocolo de manifiesto, estados locales del nodo, ACK y hashes.
- **En `origin/test`:** endpoint persistente de acuse C5→API y estado separado en administración; pruebas de backend, integración MySQL aislada e interfaz pasan.
- **Pendiente:** verificar despliegue/migración de esa revisión en Railway y observar un acuse HTTP real del C5. La consola central estaba cerrada en `/login`, por eso no se cambió el estado deseado ni se probó por radio el modo de nodo/sensor. En consecuencia no se puede afirmar aún que Operativo/Mantenimiento/Inactivo hayan completado el ciclo web→servidor→C5→nodo→C5→servidor en hardware.


## Actualización de la prueba en vivo — 13 de diciembre de 2026, 05:25

Esta sección reemplaza las afirmaciones anteriores de que no se había podido guardar el cambio de estado o de que todavía no se había observado la confirmación del servidor.

### Estado general del Nodo 4

- Guardé el estado general del Nodo 4 como **OPERATIVO** en la página oficial después de la prueba temporal de **En mantenimiento**.
- En Configuración → Gateways, el vínculo de Gate Inv (D0:CF:13:E2:48:50) mostró a las **05:25:59**: **“Gateway recibió la configuración vigente”** y **“El nodo reporta las revisiones actuales”**. La página registra, por tanto, el acuse de configuración del gateway y la revisión aplicada que reporta el nodo.
- Esto no equivale a recibir una lectura ambiental nueva.

### Telemetría y discrepancia observada

- El panel local del C5, en canal 11, muestra router conectado y API configurada, pero también **“0 con reporte en este arranque”**, “No recibido en este arranque” y “No hay una instrucción o respuesta de gestión registrada para este nodo en este arranque”. Indica además que no tiene un inventario válido de la API para pedir una lectura.
- Su última señal mostrada es −50 dBm, fuera del tiempo esperado; las entradas de diagnóstico local disponibles tienen aproximadamente 4–6 minutos.
- La página oficial conserva como último reporte **05:22:23**: A0 = **0 %** y A3 = **61.864 %**. El nodo aparece **Sin respuesta reciente** y la ficha muestra intervalo de **1 s**, mientras que el C5 local dice que espera lecturas cada **30 s** y consulta de gestión cada **600 s**.
- Los valores de A0 y A3 de las 05:22:23 son históricos respecto de esta comprobación; no los presento como lecturas actuales. A1 y A2 tampoco tienen una lectura nueva.
- Hay una discrepancia entre el acuse de revisión actual en la página administrativa y la ausencia de reportes/inventario válido que enseña el panel local del C5. Hace falta resolverla antes de declarar estable la cadena de telemetría.

### Resultado de pruebas de estados

| Prueba | Resultado observado |
|---|---|
| Sensor A3 en mantenimiento/inactivo y restaurado; Nodo 4 operativo | En la prueba previa, A0 siguió informando; A3 dejó de publicar como lectura productiva según su estado y volvió a operativo al restaurarlo. |
| Nodo 4 completo en mantenimiento y luego operativo | El cambio a Operativo quedó guardado y el servidor muestra ACK vigente. Después del cambio no se observó un reporte nuevo en el panel local del C5; prueba de extremo a extremo incompleta. No se puede atribuir la falta de reportes solo al modo sin más evidencia. |
| Nodo completo en inactivo | No probado. No lo apliqué para evitar que el equipo duerma o deje de medir. |
| Confirmación servidor ← gateway | Observada en la página administrativa a las 05:25:59. |
| Confirmación de una nueva lectura A0/A3 desde el último arranque del C5 | No observada. |
| Bomba/actuador | La página Tareas indica cero actuadores asignados. No se conectó ni energizó una bomba. |

La lógica del actuador se sigue trabajando en el chat separado **“Actuador de riego modular — Nodo 4”**. Mantener la salida desactivada hasta verificar el driver y cableado; durante un riego el nodo debe permanecer despierto para medir A0 y supervisar la condición de parada. No confundir el ACK de configuración con el ACK de fin de riego.

### Próxima verificación necesaria

1. Revisar por qué el panel local del C5, aunque ya muestra inventario válido, no registra un reporte del Nodo 4 desde el arranque actual, aunque la web administrativa indique revisión vigente.
2. Corregir la discrepancia de cadencia mostrada: 1 s en la ficha oficial frente a 30 s esperados localmente.
3. Confirmar en el panel local al menos dos ciclos nuevos de A0 y A3, y verificar que sus fechas coincidan con las que presenta la página oficial.
4. Solo después, probar cambios de estado adicionales. Mantener el Nodo 4 en **OPERATIVO** y no ejecutar inactivo general durante esta etapa.



## Corrección de estado posterior — comprobación local más reciente

La observación siguiente corrigió la lectura transitoria del panel que se anotó arriba:

- En “Sensores registrados”, el panel local del C5 ya muestra una copia válida de la configuración de la API: Nodo 4 **OPERATIVO**, lectura **30 s**, consulta de gestión **600 s**, sen0193-1 a sen0193-4 en las ranuras 16–19 (sensores SQL #5–#8). La vista advierte que esa copia puede no reflejar cambios posteriores.
- La página administrativa sigue mostrando que el gateway recibió la configuración vigente y que el nodo reporta las revisiones actuales (confirmación visible a las **05:25:59**).
- Aun así, el panel local todavía dice **“0 con reporte en este arranque”**, **“No recibido en este arranque”**, secuencia no disponible y sin respuesta/instrucción de gestión registrada para el Nodo 4 en este arranque. El RSSI −50 dBm aparece fuera del tiempo esperado y las últimas lecturas locales tienen varios minutos.
- La página pública conserva A0 = 0 % y A3 = 61.864 % a las **05:22:23**, marca **Sin respuesta reciente** e indica **1 s**. Esos valores no son actuales y la cadencia de 1 s sigue discrepando con los 30 s que muestra la configuración local.
- Por ello, la confirmación del estado/configuración **sí está observada**, pero no hay evidencia de que el C5 haya recibido una lectura nueva del Nodo 4 desde su arranque. No doy por cerrada la comunicación periódica.

En el código del gateway de esta carpeta, inicio_gateway.c define un reintento del manifiesto cada 15 s cuando falla y una actualización cada 60 s después de un éxito. La interfaz local ya muestra que obtuvo una copia válida; no se verificó por separado que el binario conectado corresponda exactamente a este checkout.

