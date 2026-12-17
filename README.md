# Sistema de monitoreo para invernadero

## Navegación rápida

- [Mapa del repositorio y recorrido de una lectura](docs/arquitectura/00-mapa-del-repositorio.md): ubica nodo, gateway, protocolo, pruebas y límites.
- [Estado real del firmware](firmware/STATUS_CANDIDATO.md): distingue código implementado, pruebas host y validación física pendiente.
- [Inventario de hardware y evidencia visual](docs/manuales/inventario-hardware.md): equipos, pines de referencia, pruebas y fotos que faltan para cerrar el inventario físico.
- [Índice de documentación](docs/README.md)
- [Manuales por perfil](docs/manuales/README.md)
- [Guía del firmware](firmware/README.md)
- [Estructura y organización del repositorio](docs/estructura-repositorio.md)
- [Índice y restauración de respaldos](docs/guia-respaldos.md)

Este es el repositorio del firmware embebido. La web y la API están en el repositorio [CimaInvernadero](https://github.com/ClubTECLA/CimaInvernadero).

La arquitectura actual busca mejorar la estructura del sistema, simplificar la comunicación y facilitar la incorporación de sensores y nodos.

## Proyecto original
El proyecto original puede consultarse en el repositorio [TECLA_Inveradero_SE](https://github.com/sushemer/TECLA_Inveradero_SE).

El sistema actual reutiliza parte de la experiencia y componentes del proyecto original, con una arquitectura y un alcance actualizados.

## Alcance de este repositorio
Aquí se mantienen los proyectos ESP-IDF de nodos y gateway, el protocolo de radio, las pruebas de módulos y la documentación embebida. La interfaz, la API y las consultas web se trabajan en [CimaInvernadero](https://github.com/ClubTECLA/CimaInvernadero). Para distinguir código presente de funciones probadas en hardware, usa el [estado del candidato](firmware/STATUS_CANDIDATO.md).

## Recursos visuales y documentación

Los diagramas muestran la asignación de referencia del firmware; no sustituyen la inspección del cableado de cada placa.

### Pinouts

![Pinout de referencia de Nodo 1 y Nodo 3: ESP32-C3, divisor en GPIO0 y DHT22 en GPIO4](docs/manuales/imagenes/pines-nodo1-y-3.svg)

![Pines de referencia por perfil para Nodo 2 C3 y Nodo 4 WROOM](docs/manuales/imagenes/pines-por-perfil.svg)

### Guías y evidencia

- [Manual de los nodos 1 y 3 C3](docs/manuales/nodo1-y-3-c3.md)
- [Manual del Nodo 2 C3](docs/manuales/nodo2-c3.md)
- [Manual del Nodo 4 WROOM y ADS1115](docs/manuales/nodo4-wroom.md)
- [Configuración de nodos, cadencia inicial y sueño](firmware/nodo/README.md)
- [Alimentación y cableado](docs/manuales/alimentacion-cableado.md)
- [Inventario de hardware y límites de las imágenes](docs/manuales/inventario-hardware.md)
- [Resultado de banco SEN0193 del Nodo 4](Pruebas/Resultados/Nodo4_SEN0193_2026-12-07.md)
- [Índice de resultados de pruebas](Pruebas/Resultados/README.md): separa corridas actuales de evidencia histórica y respaldos.
- [Estado comprobado del firmware](firmware/STATUS_CANDIDATO.md)
- [Catálogo de builds locales](firmware/BUILD_CATALOG.md)
- [Organización del repositorio](docs/estructura-repositorio.md) · [Índice de respaldos](docs/guia-respaldos.md)

## Objetivo actual
Desarrollar una arquitectura distribuida basada principalmente en nodos ESP32 instalados en diferentes zonas del invernadero. Cada nodo deberá adquirir información de los sensores conectados, identificar el origen de las mediciones y transmitirlas hacia un dispositivo central.

Además del monitoreo ambiental, la arquitectura deberá permitir la integración de actuadores cuando sean necesarios. Estos podrán ejecutar acciones locales, como activar o desactivar un ventilador, una bomba, una válvula u otro dispositivo de control, de acuerdo con las condiciones definidas para el sistema.

La comunicación de radio vigente usa ESP-NOW cuando se habilita en ambos equipos; la opción está apagada por defecto y requiere pruebas en placa. El formato anterior se conserva para compatibilidad y no es una versión distinta del producto.


## Componentes principales
- **Nodos ESP32:** leen los sensores habilitados en cada perfil y envían telemetría al gateway. El inventario contempla ESP32-C3 para los nodos 1–3 y ESP32-WROOM-32 para el nodo 4.
- **Sensores:** DHT22 para temperatura y humedad; VEML7700 para iluminancia; SEN0193 mediante ADS1115 en el nodo 4. El nodo calcula humedad estimada en porcentaje solo con calibración y validación eléctrica por canal; los milivoltios quedan como diagnóstico local. El porcentaje sigue siendo experimental y no se debe usar para control de riego.
- **Gateway:** Waveshare ESP32-C5-WIFI6-KIT-N16R8. Recibe ESP-NOW, ofrece una página local y, cuando se configura y habilita, se comunica con la API.
- **Servidor y API:** reciben y validan las lecturas individuales, conservan la hora de recepción y deduplican reintentos.
- **Aplicación web:** consulta el servidor para mostrar estados, lecturas e historial.
- **Actuadores:** no forman parte del flujo activo de monitoreo descrito aquí; no se afirma que el control físico esté implementado.

## Funcionamiento ante fallos
El gateway conserva el punto de acceso local e intenta reconectar al router con pausas escalonadas; perder Wi-Fi no reinicia el microcontrolador. El nodo reintenta la comunicación y vuelve a dormir entre intentos fallidos. La cola de telemetría del gateway es temporal en RAM; consulta el estado candidato para sus límites y para saber qué sí sobrevive a un reinicio.

## Seguridad y confiabilidad
- Los datos recibidos deberán validarse antes de almacenarse como mediciones correctas.
- Cada medición deberá incluir información que permita identificar su nodo, sensor y variable.
- La instalación de sensores, nodos, actuadores y cableado deberá realizarse sin generar riesgos para las personas, los cultivos o la infraestructura del invernadero.
- Las funciones locales de monitoreo y control no deberán depender completamente de la disponibilidad de la página web.

## Firmware
La base modular del gateway y los nodos se encuentra en [`firmware/`](firmware/):


## Referencias técnicas

Esta sección conserva referencias de diseño; no describe por sí sola el estado actual ni el inventario instalado. Para el estado comprobable, consulta [Estado real del firmware](firmware/STATUS_CANDIDATO.md).

### Comunicación entre nodo y gateway
La ruta actual usa **ESP-NOW** cuando se habilita en Kconfig; la configuración de referencia la deja apagada. El 7 de diciembre se observaron recepciones físicas parciales entre el Nodo 4 y el C5 en dos imágenes de prueba separadas. Eso no valida comandos, estabilidad ni el recorrido hasta la API; consulta el [estado del candidato](firmware/STATUS_CANDIDATO.md). Las siguientes fuentes son referencias técnicas:
- [ESP-NOW en la guía oficial de ESP-IDF](https://docs.espressif.com/projects/esp-idf/en/latest/esp32/api-reference/network/esp_now.html): API, peers, callbacks, envío, recepción y seguridad.
- [Ejemplo oficial de ESP-NOW de ESP-IDF](https://github.com/espressif/esp-idf/tree/master/examples/wifi/espnow): referencia para inicialización de Wi-Fi, registro de callbacks, peers, secuencia, CRC y colas.
- [Componente ESP-NOW de Espressif](https://github.com/espressif/esp-now): ejemplos adicionales para comunicación uno-a-muchos, muchos-a-muchos, pairing, seguridad, control y OTA.

ESP-NOW permite que los nodos se comuniquen directamente con el gateway sin Internet en cada nodo. El gateway combina esa radio con Wi-Fi y el cliente HTTP hacia CimaInvernadero cuando está configurado.

El formato de radio actual está en [`firmware/protocol/v3/`](firmware/protocol/v3/); `firmware/comun/protocolo/` conserva el formato heredado. El identificador interno `v3` nombra el formato de trama, no una versión del producto. La ruta actual incorpora validación, secuencias, ACK y reintentos; consulta el estado candidato para distinguir código de pruebas de placa.

### DHT22: temperatura y humedad relativa
El firmware del nodo incluye la lectura del DHT22 para temperatura y humedad relativa. Cada build habilita el sensor por separado; la prueba física de ADS/SEN0193 del Nodo 4 lo dejó desactivado, así que no demuestra su estado en esa imagen.

- [Driver DHT22 para ESP-IDF](https://github.com/fernandorpardo/DHT22_ESP-IDF): referencia externa para la temporización y lectura del dispositivo.
- [Repositorio anterior del firmware](https://github.com/sushemer/TECLA_Inveradero_SE): contiene la lectura, validación, checksum, límites físicos y cálculo de VPD usados como punto de partida.

Una lectura inválida no debe detener el nodo ni invalidar automáticamente las lecturas de otros sensores. La presencia del controlador en el código no demuestra que el sensor esté cableado o probado en cada unidad.

### SEN0193: porcentaje estimado y diagnóstico local
El nodo lee las entradas del SEN0193 mediante ADS1115, filtra varias conversiones y valida por canal. Solo transmite al gateway una humedad estimada en porcentaje cuando las referencias y la separación eléctrica del canal están confirmadas. Los mV se conservan en el log local; el gateway no recibe mV como humedad. La calibración por sonda y la validación física todavía limitan la confianza del porcentaje. Consulte el [resultado de banco del Nodo 4](Pruebas/Resultados/Nodo4_SEN0193_2026-12-07.md) y el [estado candidato del firmware](firmware/STATUS_CANDIDATO.md).

- [Ejemplo oficial de ADC de ESP-IDF](https://github.com/espressif/esp-idf/tree/master/examples/peripherals/adc/oneshot_read): referencia para ADC one-shot y calibración.
- [Ejemplo oficial de ADC continuo de ESP-IDF](https://github.com/espressif/esp-idf/tree/master/examples/peripherals/adc/continuous_read): referencia si posteriormente se requieren muestras frecuentes o procesamiento por bloques.

El SEN0193 está identificado y se lee por ADS1115 en el perfil del Nodo 4. Las referencias de humedad y el indicador eléctrico se configuran por canal; la prueba física del 7 de diciembre solo aceptó el porcentaje estimado de A3 y dejó A0–A2 sin publicar. Revisa el [informe por canal](Pruebas/Resultados/Nodo4_SEN0193_2026-12-07.md). El porcentaje es experimental, específico de la calibración de cada sonda y no equivale a humedad volumétrica.

### Luz ambiental y PAR
La medición de luz debe distinguir entre **iluminancia** en lux y **PAR/PPFD** para radiación útil fotosintéticamente. No son magnitudes intercambiables.

- [Componente BH1750 en ESP Component Registry](https://components.espressif.com/components/espressif/bh1750/versions/1.0.3): referencia para un sensor digital de luz ambiental por I2C.
- [Ejemplo de implementación BH1750 para ESP32/ESP-IDF](https://github.com/kimsniper/BH1750): referencia de conexión I2C y lectura en lux.
- [Ejemplos oficiales de I2C de ESP-IDF](https://github.com/espressif/esp-idf/tree/master/examples/peripherals/i2c): referencia para inicialización del bus y manejo de dispositivos I2C.

El perfil actual usa VEML7700 para iluminancia en lux; lux no equivale a PAR/PPFD. El BH1750 de las referencias anteriores es solo una alternativa de diseño, no el sensor que se debe asumir instalado. El sensor PAR definitivo y su unidad de almacenamiento siguen pendientes.

### Wi-Fi, backend y componentes ESP-IDF
- [Repositorio oficial de ESP-IDF](https://github.com/espressif/esp-idf): framework, ejemplos y versiones compatibles con el chip seleccionado.
- [Guía oficial del sistema de compilación de ESP-IDF](https://docs.espressif.com/projects/esp-idf/en/latest/esp32/api-guides/build-system.html): componentes, `CMakeLists.txt`, `idf_component.yml` y `managed_components`.
- [ESP-IDF Component Manager](https://github.com/espressif/idf-component-manager): mecanismo previsto para fijar y descargar dependencias sin copiar bibliotecas manualmente al repositorio.

El gateway mantendrá separado el transporte ESP-NOW del cliente HTTPS. La recepción de un paquete no deberá ejecutar directamente una solicitud al backend; el paquete se validará, se colocará en una cola y otra tarea decidirá si se envía, reintenta o conserva.

### Ahorro de energía y sleep
El modo de energía dependerá del tipo de dispositivo:

- El **gateway** normalmente permanecerá activo, porque debe recibir nodos, mantener diagnóstico local y atender comandos.
- Un **nodo alimentado por corriente** podrá usar modem-sleep o auto light-sleep cuando no esté realizando trabajo.
- Un **nodo alimentado por batería** podrá evaluar deep-sleep si el intervalo de medición permite desconectar Wi-Fi y ESP-NOW entre muestras.

Referencias:
- [Modos de bajo consumo de ESP-IDF en escenarios Wi-Fi](https://docs.espressif.com/projects/esp-idf/en/stable/esp32/api-guides/low-power-mode/low-power-mode-wifi.html): comparación entre modem-sleep, auto light-sleep y deep-sleep.
- [Modos de bajo consumo del sistema ESP-IDF](https://docs.espressif.com/projects/esp-idf/en/latest/esp32/api-guides/low-power-mode/low-power-mode-soc.html): funcionamiento de light-sleep, auto light-sleep, deep-sleep y wake-up.
- [Guía de sleep de ESP-IDF](https://docs.espressif.com/projects/esp-idf/en/latest/esp32/api-reference/system/sleep_modes.html): fuentes de wake-up y APIs de sleep.

Deep-sleep no debe activarse antes de definir qué datos deben conservarse en RTC/NVS, cómo se mantiene la secuencia de mensajes y cómo se recupera la configuración después del reinicio. Además, al usar deep-sleep se pierde la conexión inalámbrica y el nodo debe ejecutar nuevamente su secuencia de arranque al despertar.

### Estado de las referencias
| Tema | Referencia inicial | Estado del proyecto |
|---|---|---|
| Nodo-gateway | ESP-NOW oficial de Espressif | Recepción física parcial en banco; faltan comandos, estabilidad y API |
| Temperatura/humedad | DHT22 | Lectura implementada; validar por build y unidad |
| Humedad del suelo | SEN0193 por ADS1115 | Cuatro canales leídos en banco; solo A3 produjo porcentaje estimado; calibración y conexión física siguen en validación |
| Luz ambiental | VEML7700/I²C | Perfil implementado para lux; no equivale automáticamente a PAR |
| Ahorro de energía | modem-sleep, auto light-sleep o deep-sleep | Depende de alimentación e intervalo |
