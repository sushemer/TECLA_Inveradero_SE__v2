# Diagnóstico del gateway

## RSSI

`rssi_monitor.c` conserva en RAM las potencias RSSI observadas al recibir paquetes ESP-NOW. `/api/nodes` y la página `/` muestran último valor, min/promedio/máx de ventana, número de paquetes y edad. RSSI describe el paquete recibido; no confirma conexión actual ni salud ambiental.

## Promedio ambiental local

`reading_average.c` recibe tramas de telemetría v3 aceptadas por la lista explícita de IDs/MAC del gateway. Agrupa por nodo, ranura, medición y hashes de manifiesto/asignación; ignora duplicados, conflictos, valores no finitos, modos no operativos, estados de sensor distintos de FUNCIONANDO, RSSI y códigos no incluidos. Espera cinco muestras válidas distintas y promedia exactamente las cinco más recientes dentro de una ventana máxima de cinco horas. Si la ventana pierde muestras y quedan menos de cinco, vuelve a estado incompleto. La memoria global alcanza para cinco valores de hasta 256 series; la tabla local deduplicadora conserva 512 identidades recientes.

Los valores originales no se cambian. El promedio y la deduplicación viven en RAM, no se guardan en NVS y desaparecen al reiniciar. Esta operación no reduce despertares, consultas de sensor ni transmisiones del nodo. V3 sigue siendo opcional detrás de Kconfig y desactivado por defecto; la integración de código no equivale a una prueba en hardware ni a una verificación HTTP→radio→nodo.

## Registro y último reporte

`telemetry_cache.c/.h` está incluido en el CMake activo y conectado al receptor y al servidor local. Conserva hasta 16 lecturas individuales durante cinco horas solo cuando el nodo está operativo y el manifiesto exacto marca el sensor `EN MANTENIMIENTO`. `/api/local-readings` y la página muestran valores, salud, antigüedad y contadores; no se promedian ni se envían al API central. RSSI y estado administrativo tampoco se promedian. Todo este caché es RAM volátil y se pierde al reiniciar. El ACK de radio significa que el frame se guardó en la FIFO raw volátil, no que sobrevivirá un reinicio ni que haya espacio garantizado en el caché diagnóstico.

`local_server.c` también muestra la lista vinculada del manifiesto válido o respaldo, el último paquete recibido, el intercambio de gestión, RSSI y red. “Sin reporte” indica que no se recibió un paquete en este arranque; no es prueba de que el nodo esté desconectado. La integración y la página no se han ejecutado en un ESP32 físico.
