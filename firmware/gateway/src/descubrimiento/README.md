# Observación de nodos sin vincular

Con `CONFIG_TECLA_GATEWAY_ESPNOW_NODES_ENABLE=y`, el gateway recibe anuncios `CAPABILITIES`. La placa se identifica por su MAC de radio (17-dic-2026): si la MAC no está en el manifiesto, guarda la observación en una cola RAM acotada y la publica a la API, aunque el ID que reporte la placa coincida con el de otro nodo. Si la MAC sí está en el manifiesto, el gateway reemplaza el ID de la trama por el ID vinculado (`tecla_wire_v3_gateway_resolve_by_mac`) y la placa lo adopta al recibir la respuesta:

`POST /api/gateway/v1/discovery/candidates`

El request usa `X-Gateway-Id` y `X-Gateway-Key` del gateway registrado. Incluye `firmware_node_id`, MAC, `boot_id`, `wire_version: "v3"` y capacidades por `slot_code` y `measurement_codes`. La API responde `202` cuando guarda la observación. Este paso no asigna el nodo y no autoriza sus heartbeats, órdenes ni telemetría. La asignación requiere confirmación explícita en la plataforma.

La identidad y MAC llegan por ESP-NOW sin CCMP en la configuración actual. Una observación es solo una pista para el operador: hay que verificar la MAC leída por serial y elegir el dispositivo correcto antes de vincular.

La cola tiene 8 elementos y vive en RAM. Si no hay Wi-Fi, conserva el elemento para reintentar; fallos HTTP reencolan con una espera. Una respuesta 4xx se trata como rechazo definitivo. El reinicio del gateway descarta candidatos todavía no enviados. Si falta el ID, la clave o la URL de API, se registra el evento localmente y no se publica. El ID y la clave se configuran actualmente en `gateway_config.local.h`; la página local del ESP32 cambia Wi-Fi y URL, no credenciales.

## Prueba host

`Pruebas/Pasarela/Descubrimiento/prueba_candidato_descubrimiento.c` comprueba el JSON exacto y rechaza identidad/MAC/UUID/capacidades inválidas y buffers insuficientes. Esa prueba no ejecuta HTTP, la ruta API ni radio.
