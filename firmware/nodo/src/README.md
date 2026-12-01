# Estado actual del nodo

El CMake activo compila `app/app_main.c`. Con `CONFIG_TECLA_NODE_WIRE_V3_RADIO` habilitado, recupera identidad/configuración NVS, abre rendezvous ESP-NOW, espera instrucción del gateway, mide una vez si se solicita y espera ACK de aplicación. Si `CONFIG_TECLA_NODE_TIMER_DEEP_SLEEP` está habilitado, después arma despertar por temporizador y entra a deep sleep; al despertar, ESP-IDF reinicia la aplicación y se repite la secuencia. Sin la opción v3, solo hace una lectura local y retorna. `app_main-DESKTOP-BS27THB.c` es una variante no compilada y no describe el comportamiento activo.

El intervalo de sueño operativo es el menor entre la cadencia de lectura del manifiesto y la consulta de gestión; en inactivo/mantenimiento se usa la consulta de gestión. Como aún no hay ADC/calibración de batería, la tabla 10/20/40/60 minutos no recibe un porcentaje real: se usa la cadencia configurada por el manifiesto. La opción de sueño solo aparece con radio v3 activa y consola de provisioning desactivada; puede deshabilitarse para depuración serial.

Perfiles disponibles:

- Nodo 2: ESP32-C3, DHT22 y VEML7700.
- Nodo 4: ESP32-WROOM; perfil previsto para cuatro entradas SEN0193, actualmente no anunciadas porque el driver ADS1115 no está integrado.

La configuración de sensores está en `configuracion/configuracion_sensores.h`. El componente activo usa `TECLA_NODO_ID` del CMake raíz para compatibilidad v2 y `TECLA_SENSOR_PROFILE` para seleccionar capabilities compiladas. V3/radio, identidad persistente, configuración de manifiesto, transporte de telemetría, ACK y ciclo con sueño temporizado están implementados de forma experimental, pero aún no hay compilación ESP-IDF ni prueba física. Consulte `sensors/MEASUREMENT_POLICY.md` para rangos, filtros, intervalos de batería y límites de verificación.
