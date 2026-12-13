# Equipo: Nodo 4 con ESP32-WROOM

Esta guía describe el perfil de medición de **humedad de sustrato** probado parcialmente en banco. No es el mismo hardware/perfil que Nodo 2 C3. Para la pasarela, consulta [Gateway C5](gateway-c5.md); para cambio de pila y arnés CAT5, consulta [Alimentación y cableado](alimentacion-cableado.md).

> **Estado:** hay dos ensayos físicos separados del 7-dic-2026, con imágenes diferentes. Uno probó recepción de radio sin sensores. Otro leyó ADS1115/SEN0193. No sabemos por estas evidencias qué imagen quedó grabada finalmente. No combinamos sus resultados ni afirmamos que exista una unidad permanente con este montaje.

## 1. Componentes

| Componente | Función | Evidencia/estado |
|---|---|---|
| ESP32-WROOM-32 en DevKit V1 | Ejecuta firmware de nodo, lee periféricos y transmite por ESP-NOW. | Usado en ensayos físicos del Nodo 4; confirmar revisión exacta de la placa. |
| ADS1115 | ADC externo I²C de cuatro entradas analógicas de 16 bits según el componente/configuración del firmware. | Dirección `0x48`, bus SDA GPIO32/SCL GPIO33 en prueba. Lectura física observada. |
| SEN0193 | Sonda capacitiva que entrega señal analógica para estimar humedad de sustrato. | El firmware e informe mencionan el modelo; número de sondas conectadas y correspondencia física canal-sonda no quedaron documentados. |
| Divisor de batería | Mide voltaje de celda en ADC1 y calcula un porcentaje aproximado si está dentro del rango. | Habilitado en la imagen ADS/SEN0193; medición ADC observada fuera del rango configurado para porcentaje. |
| Caja, portasondeado y CAT5 | Protegen/sostienen la unidad y conducen señales hacia las sondas. | Material, conectores, sellado y revisión actual pendientes; el usuario indica que las sondas salen por CAT5. |

## 2. Pines y señales del ensayo

| Señal | Configuración observada | Función |
|---|---|---|
| I²C SDA | GPIO32 | Bus de control del ADS1115. |
| I²C SCL | GPIO33 | Bus de control del ADS1115. |
| ADS1115 | Dirección `0x48`, alimentación/configuración de 3.3 V | Lee cuatro canales analógicos. Revisa el puente/pin ADDR de la placa real si se cambia. |
| SEN0193 1–4 | A0, A1, A2, A3 en el código/perfil de ensayo | Cada entrada requiere confirmar sonda, etiqueta física, slot/canal y mapping central. No están confirmadas cuatro sondas instaladas. |
| Divisor de batería | Default WROOM: ADC1_CH6/GPIO34 | Cambiable por configuración; confirmar continuidad punto medio–ADC antes de usar. |
| DHT22 y VEML7700 | Deshabilitados en imagen ADS/SEN0193 | Sus drivers/perfiles no significan que se midieran en este ensayo. |

GPIO6–GPIO11 del ESP32 clásico se reservan para la memoria flash. Evita usarlos para nuevos periféricos. El GPIO34 es solo entrada, apropiado para ADC; verifica no compartir el pin con otra señal.

## 3. Ruta de medición

```mermaid
flowchart LR
  S1[Sonda SEN0193] --> A0[ADS1115 A0]
  S2[Sonda SEN0193] --> A1[ADS1115 A1]
  S3[Sonda SEN0193] --> A2[ADS1115 A2]
  S4[Sonda SEN0193] --> A3[ADS1115 A3]
  A0 --> ADC[ADS1115 0x48\nI²C GPIO32/33]
  A1 --> ADC
  A2 --> ADC
  A3 --> ADC
  ADC --> W[ESP32-WROOM\nfiltra, valida y calibra]
  W -. ESP-NOW, si enrolado y compatible .-> C5[Gateway ESP32-C5]
```

El dibujo muestra la capacidad de cuatro canales del perfil, no el número de sondas conectadas a la caja actual. Rotula las sondas como `N4-A0`, `N4-A1`, etc., solo después de seguir físicamente los conductores. La API usa mappings lógicos; no sustituyen la identificación física de cada cable.

## 4. Qué significan los valores del ensayo

El informe físico registró mV por canal y el firmware calculó un porcentaje solo cuando calibración/validación lo permitían. Resumen, siempre ligado a ese montaje e imagen:

| Canal | Resultado que se documentó | Interpretación segura |
|---|---|---|
| A0 | Alrededor de 2718 mV en condición seca de prueba; superó el extremo seco configurado. | Se omitió como lectura de humedad válida. No ajustar umbral solo para que produzca un número. |
| A1 | Alrededor de 0.5 mV sin calibración. | Diagnóstico eléctrico, no porcentaje confiable. |
| A2 | Alrededor de 599 mV sin calibración. | Diagnóstico eléctrico, no porcentaje confiable. |
| A3 | Alrededor de 2714.6–2714.8 mV; referencias anotadas de seco 2718 y mojado 977 mV; estimación ~0.19 %. | Único canal con conversión calculada en ese ensayo; no valida agronómicamente la sonda ni equivale a una humedad de riego real. |
| Batería | Entrada ADC promediada ~454 mV y fuera del rango configurado. | Lectura inválida para porcentaje; **no significa batería al 0 %**. Se debe comparar divisor y tensión real con multímetro. |

La prueba usó ESP-IDF 5.5.2, ESP32-WROOM DevKit V1, ADS1115 0x48, cinco muestras por canal, SEN0193/divisor habilitados y DHT22/VEML7700 deshabilitados. Se observaron confirmaciones locales del gateway en ciclos 2–4, pero no manifest/API/BD/web. No usar ese porcentaje para decidir riego.

## 5. Calibrar una sonda nueva

Para cada canal físico, por separado:

1. Identifica qué sonda llega al borne A0/A1/A2/A3 y anota etiqueta del cable.
2. Revisa que la salida no exceda la tensión permitida del ADS1115 ni el rango configurado.
3. Mide varias veces en condiciones secas reproducibles y registra mediana/temperatura/sustrato.
4. Repite en condición húmeda definida, sin sumergir componentes electrónicos si no están diseñados para eso.
5. Configura referencias seca/mojada para ese canal y valida presencia eléctrica.
6. Comprueba que `seco > mojado` para esta orientación de salida y que la medida permanece dentro de rango.
7. Contrasta con observación del sustrato o un instrumento de referencia antes de usar el porcentaje operativamente.
8. Registra fecha, sustrato, instalación, firmware/configuración y resultados. No copies endpoints A3 a las otras entradas.

El firmware incluye límites, banda ambigua/histéresis y persistencia de clasificación. Una clasificación de presencia eléctrica no certifica que la sonda esté enterrada, mida humedad real o sea apta para intemperie.

## 6. Cable y movimiento

El usuario informó que el arnés de sondas sale del case por CAT5 y que el conjunto actual no debe tratarse como cable para intemperie o movimiento repetido. Evita jalar, retorcer, doblar cerrado, pisar o usar el cable como asa. La correspondencia de pares/conductores no está documentada; no supongas T568A/B ni confundas un arnés de sensores con Ethernet. Sigue el [procedimiento común de cableado](alimentacion-cableado.md).

## 7. Ensayos separados y fuentes

- [Informe ADS1115/SEN0193 del 7-dic-2026](../../Pruebas/Resultados/Nodo4_SEN0193_2026-12-07.md): conversión y límites por canal.
- [Informe de recepción Nodo 4 + C5](../../Pruebas/Resultados/Nodo4_C5_radio_2026-12-07.md): radio sin sensores/enrolamiento.
- [README del nodo](../../firmware/nodo/README.md)
- [Política de medición](../../firmware/nodo/src/sensors/MEASUREMENT_POLICY.md)
- [Controlador ADS1115](../../firmware/nodo/src/sensors/ads1115.c)
- [Configuración de pines/sensores](../../firmware/nodo/src/configuracion/configuracion_sensores.h)
- [Inventario y guía de los demás equipos](inventario-hardware.md)
