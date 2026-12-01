# Caché local de lecturas en mantenimiento

## Comportamiento implementado

`telemetry_cache.c/.h` está incluido en el CMake activo del gateway y conectado al receptor v3 y a la página local. Al recibir una telemetría, usa la revisión exacta de manifiesto y asignación del frame; solo guarda lecturas cuyo nodo está administrativamente operativo y cuyo sensor está `EN MANTENIMIENTO`. No infiere mantenimiento a partir de `sensor_health`.

La caché conserva lecturas individuales, no medias: firmware_node_id, sensor SQL, boot_id, secuencia, ranura, medición, estado de salud, valor y hashes usados al recibirla. No contiene RSSI y no alimenta el serializador de la API. La telemetría central filtra por separado los sensores en mantenimiento.

Capacidad y caducidad son límites del prototipo: hasta 16 lecturas en total para el gateway, por cinco horas desde que se recibieron. Al llenarse, rechaza la nueva entrada y cuenta el desbordamiento; la página muestra cuántas entradas hay, duplicados, conflictos y desbordamientos. Al vencer el plazo, elimina la entrada. El caché es RAM volátil y se pierde al reiniciar. El ACK de radio confirma que el frame completo entró en la cola raw volátil del gateway; no es una garantía de que la entrada sobreviva un reinicio ni de que haya espacio en este caché de diagnóstico.

La deduplicación usa firmware_node_id + boot_id + seq + ranura + medición. Un reenvío idéntico no crea una segunda fila; el mismo identificador con sensor, valor, estado o revisión diferente cuenta como conflicto y no reemplaza la original. Frames sin el manifiesto exacto, con ranura/tipo no asignado, valores no finitos, identidad inválida o timestamp monotónico futuro no se muestran como lecturas válidas.

## Página local

`GET /api/local-readings` devuelve un snapshot con `kind=gateway_local_maintenance_samples`, `durability=volatile_ram_lost_on_gateway_restart`, lecturas individuales, antigüedad y estadísticas. La página `/` las presenta en la tabla “Lecturas en mantenimiento: solo en este gateway”. La interfaz indica la capacidad y caducidad; la lista no se envía al servidor web central ni se guarda en NVS.

## Verificación y límites

`tests/telemetry_cache_test.c` valida política de estados, capacidad, overflow, caducidad, valores inválidos, deduplicación/conflicto, selección mediante manifiesto exacto y pérdida al reinicializar el caché. Es evidencia host del módulo C; no demuestra ejecución ESP-IDF, recepción real ni renderizado en una placa. V3 continúa desactivado por defecto. Sensores no conectados o no declarados por un manifiesto válido no producen datos en esta tabla.
