# Pruebas en PC de la pasarela

Esta carpeta reúne pruebas de módulos C del gateway que pueden compilarse y ejecutarse en una PC. No se incorporan al firmware ESP-IDF ni sustituyen una prueba con ESP32, radio o API real.

| Carpeta | Qué cubre |
|---|---|
| [Comandos](Comandos/) | Cola durable y traducción de órdenes entre API y radio. |
| [Descubrimiento](Descubrimiento/) | Validación y formato de candidatos de nodo. |
| [Diagnósticos](Diagnosticos/) | RSSI, promedio en RAM y caché local de lecturas. |
| [Red](Red/) | Construcción de URL y espera entre reintentos de Wi-Fi. |
| [Registro](Registro/) | Registro de nodos y validación de la copia de manifiesto. |
| [Telemetría](Telemetria/) | Mapeo de muestras/configuración y guard para no enviar RSSI al API. |

Los archivos `prueba_*.c` se compilan contra el módulo correspondiente. El script `Telemetria/verificar_exclusion_rssi_api.ps1` comprueba de forma estática que RSSI no se envíe a la API. Estas pruebas no forman parte del CMake ESP-IDF; sus comandos se mantienen separados de la configuración de la placa.

El código que se instala permanece en `firmware/gateway/src/`. La lista de fuentes de producción está en `firmware/gateway/src/CMakeLists.txt`.
