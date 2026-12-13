# Colas y FIFO

El gateway mantiene dos almacenes distintos:

- telemetry_queue contiene lecturas ESP-NOW en RAM, capacidad 8. Un reinicio las pierde. El firmware actual confirma al nodo después de que el backend responde 2xx.
- `cola_comandos.c` guarda órdenes en NVS: FIFO activa de 8 y lista de auditoría de hasta 8 resultados UNKNOWN_CONFIRMED. Las dos zonas tienen contadores separados.

El snapshot NVS es versión 4, con checksum y tamaño verificado. Las migraciones de esquema NVS, protocolo radio y API son independientes. Un snapshot v3 o corrupto devuelve error y no se borra ni sobrescribe. El firmware debe conservar esa partición y recuperar comandos pendientes por reconciliación con el servidor antes de actualizarla manualmente; este módulo aún no automatiza la migración v3 porque no puede inferir config_revision_target a partir del formato anterior.

## Identidad y revisión de configuración

Cada registro conserva el command_id UUID del backend, firmware_node_id uint32, queue_sequence local del gateway, payload y vencimientos. La deduplicación compara comando, nodo, tipo, payload, config_revision_expected, config_revision_target y expires_at; una diferencia para el mismo command_id se rechaza.

config_revision_expected es la última revisión aplicada que conoce el nodo; puede ser 0 si aún no se confirmó ninguna. config_revision_target es la nueva revisión deseada, debe ser mayor que expected. El ACK lleva de vuelta expected. APPLIED solo se acepta si config_revision_applied == config_revision_target. No se compara applied con expected.

## Estados del comando y ACKs

- RECEIVED_GATEWAY: el comando está guardado en la FIFO activa de NVS.
- WAITING_NODE_ACK: un dispatch de servidor autorizó un intento lógico, el gateway persistió su lease y el contador de intento, y puede transmitir una vez.
- RECEIVED_NODE: ACK de aplicación correlacionado por command_id, firmware_node_id, config_revision_expected, boot_id y seq. No es terminal. Si este ACK intermedio se pierde, un APPLIED/REJECTED correlacionado puede llegar directamente desde WAITING_NODE_ACK; la cola acepta el resultado terminal porque ya existe un dispatch consumido.
- APPLIED / REJECTED: resultado terminal del nodo. Se conserva en NVS hasta que el servidor confirme que persistió el ACK.
- NO_CONFIRMATION_UNKNOWN: el endpoint /status confirmó que venció. No significa que el nodo no ejecutara el comando. No se reintenta ni se libera todavía la cabeza.
- UNKNOWN_CONFIRMED: el POST NO_CONFIRMATION_UNKNOWN fue confirmado durablemente por el servidor con ack_stage=UNKNOWN_CONFIRMED, result_status=UNKNOWN, gateway_queue_terminal=true y remove_reported=true. El módulo mueve la orden de la FIFO activa al deadletter y libera la cabeza sin declararla aplicada.

El ACK de UNKNOWN puede omitir boot_id y seq cuando el nodo nunca confirmó recepción. Si se incluyen, deben venir juntos y el parser/API los valida. RECEIVED, APPLIED y REJECTED requieren boot_id y seq; expected debe coincidir con el registro. APPLIED requiere además que applied coincida con target. Un terminal directo necesita un dispatch ya autorizado; si ya se guardó un ACK previo del mismo boot, la secuencia terminal debe ser mayor. Un terminal posterior a RECEIVED_NODE también debe conservar el mismo boot y avanzar la secuencia.

Un ACK terminal tardío correlacionado puede actualizar un deadletter UNKNOWN_CONFIRMED a APPLIED o REJECTED; el resultado se conserva hasta el ACK durable del backend. La API acepta esta reconciliación desde SIN_CONFIRMACION durante una ventana configurable, 30 días por omisión y entre 1 y 365 días. Tras el vencimiento, /status puede confirmar result_unknown_final=true y remove_reported=true; finalize_unknown_deadletter() retira el tombstone local porque el servidor ya cerró esa reconciliación. La fila e historial del comando permanecen en el backend.

## Puente de ACK wire v3

El procesador del gateway ahora reconoce `COMMAND_ACK` recibido por ESP-NOW cuando la opción de radio v3 está habilitada. Antes de tocar la cola, exige que el firmware ID y la MAC de origen estén vinculados en el registro cargado. El puente `commands/puente_ordenes_radio.c` valida el command_id, nodo, revisiones, boot_id, secuencia y etapa; APPLIED debe declarar exactamente la revisión target. La cola valida además que el estado previo permita esa transición y guarda el ACK en NVS. Los ACK APPLIED/REJECTED tardíos pueden actualizar su tombstone correlacionado.

La prueba host `Pruebas/Pasarela/Comandos/prueba_puente_ordenes_radio.c` cubre el mapeo y el rechazo de envelopes incompatibles. No prueba el transporte ESP-NOW ni la persistencia NVS.

El puente serializa el payload `COMMAND_CONFIG` como bytes wire v3 dentro de la FIFO NVS; no guarda el JSON del servidor ni un encabezado de radio obsoleto. Al despachar reconstruye la trama con el `firmware_node_id`, `boot_id` del nodo despierto y secuencia nueva del intento, y vuelve a validar UUID, longitud, versión, slots y revisiones antes de transmitir. La prueba host cubre serialización, reconstrucción por sesión y sobres de identidad/revisión incompatibles. El consumidor HTTP está conectado en `firmware/gateway/src/aplicacion/inicio_gateway.c`: consulta órdenes, valida status→lease→dispatch, persiste en FIFO antes de radio y reporta resultados al API. Esta integración está detrás de opciones v3 y aún no tiene build ESP-IDF ni prueba de extremo a extremo con gateway, API y nodo reales.

La zona deadletter tiene capacidad fija 8. Si está llena, release_unknown() devuelve ESP_ERR_NO_MEM y conserva el UNKNOWN en la cabeza activa; no descarta auditoría ni avanza la FIFO. En producción, generar alerta al alcanzar 6/8 tombstones y monitorear la ocupación; no aceptar uso sostenido sin definir capacidad, retención y procedimiento de guardia. Para liberar espacio, consultar /status por cada UNKNOWN, esperar a que el backend confirme result_unknown_final=true y remove_reported=true al terminar la ventana tardía, ejecutar finalize_unknown_deadletter() y verificar que disminuyó el contador. Para APPLIED/REJECTED, retirar solo después del ACK durable individual del backend. Si el backend aún no confirma estado final, conservar el tombstone y escalar; no borrar NVS ni liberar FIFO manualmente.

## Lease one-shot, retry y reinicios

Para cada transmisión el consumidor debe seguir, en orden:

1. Consultar GET /commands/{id}/status; el estado pending o ttl_remaining_seconds solos no autorizan radio.
2. Solicitar un lease nuevo. El backend devuelve UUID delivery_lease_id y lease_seconds_remaining, como máximo 30 segundos y no más que el TTL.
3. Consumirlo con /dispatch. Solo HTTP 200 con delivery_authorized=true, radio_send_budget=1, delivery_lease_id, delivery_lease_expires_at, lease_seconds_remaining y delivery_attempts creciente habilita el intento lógico.
4. Convertir lease_seconds_remaining a deadline de reloj monotónico local; llamar mark_dispatch_authorized() antes de radio. El snapshot persiste el ID usado, el número de intento del servidor y el estado WAITING_NODE_ACK. Un ID repetido, vencido, de otra orden, con attempt antiguo o con budget distinto de 1 se rechaza.
5. Enviar una vez por ese dispatch y esperar ACK. Si hay timeout, llamar mark_retry(); esto solo devuelve la orden a RECEIVED_GATEWAY. La siguiente transmisión necesita status, lease y dispatch nuevos.

El lease es de un uso para un intento lógico, no garantiza exactamente una transmisión física. Puede haber reintentos entre leases; el protocolo es al menos una vez. El nodo debe deduplicar por command_id y aplicar comandos idempotentes. delivery_attempts se copia desde el servidor para reconciliar una respuesta perdida antes de persistirla localmente.

Al reiniciar, WAITING_NODE_ACK y RECEIVED_NODE vuelven a RECEIVED_GATEWAY, conservando command ID, revisiones, número de intentos, último lease y ACK del nodo. La autorización monotónica no se reutiliza: se consulta status y se obtiene otro lease. NO_CONFIRMATION_UNKNOWN permanece sin retransmitir hasta que el servidor confirme UNKNOWN_CONFIRMED.

Las secuencias de ACK son crecientes dentro de un boot_id y no envuelven: el nodo rota boot_id antes de UINT32_MAX. El ACK tardío debe usar el mismo boot y una secuencia mayor si ya había ACK previo; si no había, se guarda la identidad del ACK terminal.

## Persistencia, reintentos y límites actuales

Cada enqueue, dispatch autorizado, retry, ACK de nodo, transición a UNKNOWN, confirmación de UNKNOWN, reconciliación tardía y retiro de resultado escribe y confirma el snapshot NVS antes de actualizar RAM. La cola activa y deadletter son independientes de la caché de telemetría. La cola llena rechaza nuevas órdenes sin expulsar registros anteriores.

tecla_gateway_command_queue_retry_delay_ms() calcula backoff 1, 2, 4…60 s; TECLA_GATEWAY_COMMAND_GAP_MS define 1 s entre órdenes terminales. El consumidor HTTP→radio está conectado en `inicio_gateway.c`, detrás de la opción v3: sondea `/pending` cada 15 s, consulta `/status`, obtiene un lease y dispatch de un solo uso, persiste autorización antes de transmitir y reporta ACK/resultados. Durante un despertar dispone de hasta 9 s; el nodo mantiene su ventana de gestión v3 abierta hasta 10 s. Cada llamada HTTP tiene timeout de 1.2 s. Tras reiniciar, el gateway consulta el estado central antes de reintentar; si la API ya tiene un resultado terminal autenticado, reconcilia NVS y retira la orden sin retransmitir. El protocolo es al menos una vez, no exactly-once.

Esta integración está implementada en código, pero todavía no se ha compilado con ESP-IDF ni probado con gateway/nodo reales o contra la API desplegada. La ruta actual de radio sigue apagada por defecto. Las pruebas host no emulan HTTP ni radio; `Pruebas/Pasarela/Comandos/prueba_reconciliacion_cola_comandos.c` cubre recuperación de un resultado central, correlación de identidad/revisión, resultado terminal directo tras dispatch y reconciliación tardía de un tombstone UNKNOWN. Una orden no se presenta como recibida o aplicada solo porque llegó al gateway: debe existir ACK correlacionado del nodo o estado terminal autenticado del servidor.
