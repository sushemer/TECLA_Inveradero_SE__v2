# Caché local de lecturas de diagnóstico

## Comportamiento implementado

`cache_telemetria.c/.h` está incluido en el CMake activo del gateway y conectado al receptor y a la página local. Usa la revisión exacta de manifiesto y asignación del frame; no infiere estados administrativos a partir de `sensor_health`. Guarda localmente: (a) de un nodo OPERATIVO, sensores EN MANTENIMIENTO; y (b) de un nodo EN MANTENIMIENTO, sensores OPERATIVOS o EN MANTENIMIENTO. Sensores INACTIVOS/RETIRADOS y todos los sensores de un nodo INACTIVO se filtran. El nodo INACTIVO solo informa heartbeat y batería.

La caché conserva lecturas individuales, no medias: firmware_node_id, sensor SQL, boot_id, secuencia, ranura, medición, estado de salud, valor y hashes usados al recibirla. No contiene RSSI y no alimenta el serializador de la API. La telemetría central filtra por separado los sensores en mantenimiento.

Capacidad y caducidad son límites del prototipo: hasta 16 lecturas en total para el gateway, por cinco horas desde que se recibieron. Al llenarse, elimina la lectura con la captura monotónica más antigua, incrementa `evicted_oldest_count` y guarda la nueva; si varias tienen el mismo tiempo, elimina la que aparece primero. La página muestra cuántas entradas hay, duplicados, conflictos y retiradas. Al vencer el plazo, elimina la entrada. El caché es RAM volátil y se pierde al reiniciar. El ACK de radio confirma que el frame completo entró en la cola raw volátil del gateway; no garantiza que el diagnóstico sobreviva un reinicio ni que tenga un espacio reservado en esta caché.

La deduplicación usa firmware_node_id + boot_id + seq + ranura + medición. Un reenvío idéntico no crea una segunda fila; el mismo identificador con sensor, valor, estado o revisión diferente cuenta como conflicto y no reemplaza la original. Frames sin el manifiesto exacto, con ranura/tipo no asignado, valores no finitos, identidad inválida o timestamp monotónico futuro no se muestran como lecturas válidas.

## Página local

`GET /api/local-readings` devuelve un snapshot con `kind=gateway_local_diagnostic_samples`, `durability=volatile_ram_lost_on_gateway_restart`, lecturas individuales, modo del nodo, estado administrativo del sensor, antigüedad y estadísticas. La página `/` las presenta como “Diagnóstico local de sensores”. La interfaz indica la capacidad y caducidad; la lista no se promedia, no se envía al servidor web central y no se guarda en NVS.

## Verificación y límites

`Pruebas/Pasarela/Diagnosticos/prueba_cache_telemetria.c` valida política de estados, capacidad con expulsión de la entrada más antigua, conservación de la muestra nueva, caducidad, valores inválidos, deduplicación/conflicto, selección mediante manifiesto exacto y pérdida al reinicializar el caché. Es evidencia host del módulo C; no demuestra ejecución ESP-IDF, recepción real ni renderizado en una placa. La ruta actual de radio continúa desactivada por defecto. Sensores no conectados o no declarados por un manifiesto válido no producen datos en esta tabla.

Las ranuras SEN0193 A0–A3 aceptan humedad del sustrato (medición 4) en el diagnóstico local cuando el nodo o el sensor está en mantenimiento. En modo operativo también se conserva el estado inválido del canal como diagnóstico, incluso si aún no hay `tipo_dato_id` de humedad en el manifiesto; ese estado nunca entra a la API productiva ni al promedio. Si la salud no es `FUNCIONANDO`, el firmware debe enviar el centinela `-1`; la página lo presenta como “Sin valor”, nunca como porcentaje. Si la salud es `FUNCIONANDO`, solo se acepta un porcentaje de 0 a 100 y con asignación de medición válida. El diagnóstico de voltaje en mV sigue siendo una medición local distinta.
