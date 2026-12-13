# Decisiones de diseño

## Alcance y fuentes de verdad

- El repositorio embebido contiene firmware de nodo y gateway, protocolo de radio, herramientas de banco y pruebas host.
- CimaInvernadero contiene backend/API y aplicación web. Su contrato vigente está en docs/API_GATEWAY_V1.md.
- Para el estado actual del firmware, usa firmware/STATUS_CANDIDATO.md: distingue código, pruebas host y validación pendiente en placa. Los talleres y prototipos de Pruebas no definen por sí mismos el firmware activo.

## Identidad y configuración

- firmware_node_id, MAC física y nodo SQL son identidades distintas. La identidad de firmware se provisiona en NVS; el gateway se asocia explícitamente mediante el manifiesto.
- Los sensores se seleccionan por separado en menuconfig, con GPIO, canales ADC y opciones I²C. Se mantiene un árbol de código común, no una copia por nodo.
- La placa objetivo del gateway es Waveshare ESP32-C5-WIFI6-KIT-N16R8. Su LED RGB WS2812B usa GPIO27 según el esquemático y el firmware del gateway sí lo controla; está habilitado por defecto y su brillo se ajusta en menuconfig. GPIO27 también interviene en el arranque.

## Radio, fallos y persistencia

- Los equipos nuevos usan el formato de radio vigente; el formato heredado se conserva para compatibilidad. Los identificadores internos del formato no son versiones del producto.
- El nodo guarda configuración/cadencia y canal confirmado en NVS. Un corte completo reinicia el contador de reintentos; después de un reinicio del gateway, el primer rendezvous puede solicitar una muestra de recuperación.
- La cola de telemetría, RSSI, promedios y lecturas de mantenimiento del gateway son RAM volátil. La cola de comandos y el último manifiesto validado sí usan NVS. Si se llena la cola raw, se conserva la trama en curso y se expulsa la más antigua pendiente.
- El gateway sigue el canal del router cuando se conecta; los nodos buscan un canal mediante una respuesta correlacionada. Una desconexión Wi-Fi no debe reiniciar el gateway.

## Datos, hora y energía

- El servidor conserva lecturas originales. Los promedios del gateway son temporales en RAM y no reemplazan muestras.
- Sin UTC confiable, el servidor registra hora de recepción; la captura queda sin hora confirmada. El nodo solo conoce tiempo relativo desde su arranque.
- Los intervalos automáticos por batería son estimaciones hasta calibrar cada circuito y química con mediciones reales. El ADS1115/SEN0193 reporta mV; no se presenta como porcentaje de humedad sin calibración.

## Límites de validación

- Las pruebas host verifican módulos aislados; no sustituyen build ESP-IDF, prueba de radio, medición de consumo, página local ni recorrido HTTP completo.
- OTA y cifrado de radio no forman parte del alcance validado actual.

