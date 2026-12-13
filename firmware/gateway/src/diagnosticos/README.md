# Diagnóstico del gateway

## RSSI

`monitor_rssi.c` conserva en RAM las potencias RSSI observadas al recibir paquetes ESP-NOW. `/api/nodes` y la página `/` muestran último valor, min/promedio/máx de ventana, número de paquetes, edad y próxima hora esperada. El vencimiento se calcula desde la cadencia de lectura/gestión conocida, con tolerancia `max(30 s, 20%)`; si no hay información reciente se usa la cadencia de gestión del manifiesto o 600 s provisional. RSSI describe el paquete recibido; no confirma conexión actual ni salud ambiental.

## Promedio ambiental local

`promedio_lecturas.c` recibe tramas de telemetría v3 aceptadas por la lista explícita de IDs/MAC del gateway. Agrupa por nodo, ranura, medición y hashes de manifiesto/asignación; ignora duplicados, conflictos, valores no finitos, modos no operativos, estados de sensor distintos de FUNCIONANDO, RSSI y códigos no incluidos. Calcula la media con las muestras válidas disponibles y conserva hasta las cinco más recientes; cada muestra vence después de cinco veces el intervalo de lectura que informó su propio nodo. Desde tres muestras se excluye un valor mínimo y uno máximo; con una o dos se usan todas. Si vencen muestras, recalcula el resultado con las restantes. La memoria global alcanza para cinco valores de hasta 256 series; la tabla local deduplicadora conserva 512 identidades recientes.

Los valores originales no se cambian. El promedio y la deduplicación viven en RAM, no se guardan en NVS y desaparecen al reiniciar. Esta operación no reduce despertares, consultas de sensor ni transmisiones del nodo. V3 sigue siendo opcional detrás de Kconfig y desactivado por defecto; la integración de código no equivale a una prueba en hardware ni a una verificación HTTP→radio→nodo.

## Registro y último reporte

`cache_telemetria.c/.h` está incluido en el CMake activo y conectado al receptor y al servidor local. Conserva hasta 16 lecturas individuales durante cinco horas cuando el nodo está en mantenimiento y el sensor está operativo o en mantenimiento, o cuando un nodo operativo tiene un sensor en mantenimiento. Los sensores inactivos/retirados y todos los sensores de un nodo inactivo se filtran; el nodo inactivo solo informa heartbeat/batería. `/api/local-readings` y la página muestran modo del nodo, estado administrativo del sensor, valor, salud, antigüedad y contadores; no se promedian ni se envían al API central. RSSI y estado administrativo tampoco se promedian. Todo este caché es RAM volátil y se pierde al reiniciar. Si está lleno, elimina la lectura más antigua y acepta la nueva; el contador de expulsiones se muestra localmente. El ACK de radio significa que el frame entró en la FIFO raw volátil, no que sobrevivirá un reinicio ni que haya espacio garantizado en el caché diagnóstico.

`servidor_local.c` también muestra la lista vinculada del manifiesto válido o respaldo, el último paquete recibido, el intercambio de gestión, RSSI y red. “Sin reporte” indica que no se recibió un paquete en este arranque; no es prueba de que el nodo esté desconectado. La integración y la página no se han ejecutado en un ESP32 físico.
