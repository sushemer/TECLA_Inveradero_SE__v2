# Diagnóstico del gateway

## RSSI

`rssi_monitor.c` conserva en RAM las potencias RSSI observadas al recibir paquetes ESP-NOW. `/api/nodes` y la página `/` muestran último valor, min/promedio/máx de ventana, número de paquetes y edad. RSSI describe el paquete recibido; no confirma conexión actual ni salud ambiental.

## Promedio ambiental local

`reading_average.c` recibe tramas de telemetría v3 aceptadas por la lista explícita de IDs/MAC del gateway. Agrupa por nodo, ranura, medición y hashes de manifiesto/asignación; ignora duplicados, conflictos, valores no finitos, modos no operativos, estados de sensor distintos de FUNCIONANDO, RSSI y códigos no incluidos. Espera cinco muestras válidas distintas y promedia exactamente las cinco más recientes dentro de una ventana máxima de cinco horas. Si la ventana pierde muestras y quedan menos de cinco, vuelve a estado incompleto. La memoria global alcanza para cinco valores de hasta 256 series; la tabla local deduplicadora conserva 512 identidades recientes.

Los valores originales no se cambian. El promedio y la deduplicación viven en RAM, no se guardan en NVS y desaparecen al reiniciar. Esta operación no reduce despertares, consultas de sensor ni transmisiones del nodo. V3 sigue siendo opcional detrás de Kconfig y desactivado por defecto; la ruta de radio/API completa aún no está integrada.

## Registro y último reporte

`local_server.c` muestra la lista vinculada que recibió desde manifiesto o configuración de respaldo, junto con el último paquete recibido. Un dato ausente se presenta como “sin reporte”; no se infiere que el nodo está fuera de línea. La caché de estado del nodo es RAM y no persiste después del reinicio.

`telemetry_cache.c/.h` sigue fuera de `src/CMakeLists.txt`; no forma parte del firmware activo.
