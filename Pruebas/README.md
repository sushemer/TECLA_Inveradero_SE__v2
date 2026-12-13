# Pruebas del sistema embebido

Esta carpeta contiene bancos independientes, pruebas host de la pasarela y resultados físicos. El índice distingue qué se probó y qué no.

## Bancos

- **Prueba 1:** ejemplos iniciales de ESP-NOW y lectura de MAC; material de referencia.
- **Prueba 2:** prototipo nodo–gateway con sensores y ACK; no sustituye la integración actual.
- **Prueba 3 bidireccional:** prueba aislada PING/ACK entre dos placas. No usa sensores, API, asociación Wi-Fi ni sueño profundo.
- **Banco de consumo, numerado como Prueba 4:** se conserva en `Prueba_3/` para no romper builds y referencias; no es el firmware operativo.
- **Pasarela:** pruebas host independientes del build ESP-IDF.
- **Pruebas unitarias:** junto a `firmware/nodo/tests/`, `firmware/comun/operacion/` y `firmware/protocol/v3/tests/`.
- **Resultados:** informes fechados en `Resultados/`.

Consulta el [índice de resultados](Resultados/README.md).

## Resultado físico más reciente: Nodo 4 + C5

La corrida del [11 de diciembre de 2026](Resultados/Nodo4_C5_API_2026-12-11.md) confirma 11 reportes de 30 s, lectura porcentual de SEN0193 A0 aceptada por el gateway y registros nuevos persistidos en la API. El RSSI observado fue −54 a −51 dBm; cola y descartes del C5 quedaron en cero. A1 se detectó desconectado; A2/A3 informaron lectura inválida; la batería quedó en 454 mV sin porcentaje. La imagen se mantuvo despierta.

Como histórico separado, el [ensayo ADS/SEN0193 del 7-dic](Resultados/Nodo4_SEN0193_2026-12-07.md) midió A0–A3 y solo aceptó una conversión porcentual en aquella imagen. No mezcles sus mV con la corrida actual. La prueba de radio-only del 7-dic está en un informe distinto.

## Host y límites

Nueve pruebas host con GCC C11 estricto pasaron en esta revisión: ADS1115, estimador/validación de humedad, promedio, estimador de batería, búsqueda de canal, ciclo de nodo, horario de despertar y escenarios de conectividad/cola/ACK. Son simulaciones de lógica y no prueban una placa.

## Pendiente para cerrar la integración

- Confirmar A0 seca/mojada con circuito final y calibración estable.
- Verificar pull-down de 47 kΩ y detección sensor presente/ausente, canal por canal; A2/A3 aún no clasifican correctamente.
- Medir divisor de batería frente a multímetro y obtener porcentaje válido.
- Probar físicamente órdenes y respuesta de operativo, mantenimiento e inactivo.
- Validar sueño/despertar real después de esta prueba despierta.
- Comprobar recuperación del manifiesto NVS tras reinicio sin Internet.
- Completar la vinculación y prueba de Nodo 3; la API también muestra Nodo 1 y Nodo 2 atrasados.
- Volver a verificar visualmente el dashboard oficial; la API sí recibió, pero no quedó sesión activa en la pestaña durante esta corrida.

Incluye fecha, placa, hash/configuración, cableado conocido, observación y límite de lo que la evidencia demuestra en cada informe.
