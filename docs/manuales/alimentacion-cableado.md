# Alimentación, batería y cableado

Documento común para mantenimiento físico de los nodos. Los perfiles por placa están en [Nodo 2 C3](nodo2-c3.md), [Nodo 4 WROOM](nodo4-wroom.md) y [Gateway C5](gateway-c5.md).

> **Detén el trabajo si la polaridad no está clara, hay humedad, daño, calentamiento, corrosión o una batería hinchada.** Los perfiles escritos y los colores de cable no sustituyen etiquetas de la placa, diagrama del montaje real ni una medición.

## 1. Referencia de alimentación del Nodo 2

![Composición gráfica de referencia para alimentación del Nodo 2: celda 18650, portapilas, switch SPST, buck-boost TPS63020, ESP32-C3 y divisor. No es foto de una unidad ensamblada.](imagenes/referencia-alimentacion-nodo2.png)

```mermaid
flowchart LR
  BAT[Celda de química por verificar] -->|VCC| HOLDER[Portapilas 18650]
  HOLDER --> SW[Switch SPST]
  SW -->|VIN| REG[TPS63020 de referencia]
  REG -->|3.3 V| C3[ESP32-C3]
  BAT --> R1[R1 220 kΩ referencia]
  R1 --> MID[Punto medio]
  MID -->|ADC1_CH0/GPIO0 C3| ADC[ADC]
  MID --> R2[R2 100 kΩ referencia]
  R2 --> GND[GND común]
  REG --- GND
  C3 --- GND
```

La composición rotula la celda como LiFePO₄ 18650, 3.2 V nominal y muestra 1400 mAh. No está comprobado que esa sea la química/capacidad instalada hoy. Muestra un portapilas, switch SPST, módulo buck-boost TPS63020, salida regulada 3.3 V y capacitores de 10 µF en entrada/salida. El divisor 220 kΩ/100 kΩ es una rama de medición independiente; confirma los valores y el pin ADC reales antes de usar la estimación. Los proyectos Proteus de referencia y el SPICE del TPS63020 no muestran USB ni un cargador de batería; tampoco validan el comportamiento simultáneo de USB y pila en la placa montada. No uses el USB del nodo para cargar la celda ni conectes a la vez USB y batería hasta comprobar físicamente la ruta y la protección contra retorno.

No conectes directamente una celda a 3V3 sin conocer el diseño, no intercambies LiFePO₄ por Li-ion basándote solo en tamaño 18650 y no conectes una pila en paralelo con otra fuente. La química, cargador y protecciones deben ser compatibles.

## 2. Convención de colores informada

La convención reportada para el montaje es rojo para VCC, negro para GND y en el tramo superior del portapilas un conductor blanco puede ser GND. El positivo de batería podría aparecer rojo, amarillo o similar. En mazos modificados, DATA/I²C también puede usar otro color. Por tanto:

- El color es una pista local, no una norma universal ni una prueba de polaridad.
- Sigue cada conductor de extremo a extremo y lee etiquetas `+`, `−`, `VCC`, `GND`, `VIN` y `3V3`.
- No intercambies entrada de celda y salida de regulador.
- Si no coincide la etiqueta con el color, no energices para probar; detente y mide/consulta.

## 3. Reemplazar la pila

El procedimiento completo está en [Procedimiento seguro de sustitución de pila y reinicio](procedimiento-sustitucion-pila-y-reinicio.md). Confirma primero que la guía corresponde a la unidad: switch que aísla la batería, química/polaridad identificadas, fuentes USB retiradas y riel sin tensión verificado. No retires una batería bajo carga ni mantengas USB y pila conectados a la vez si esa ruta no está validada. Si el circuito real o la celda no se pueden identificar, detente y pide revisión técnica.

## 4. SEN0193 con salida por CAT5

El usuario reporta que las sondas salen del case por cable CAT5. Para el montaje actual, este tendido no debe tratarse como apto para exterior ni para movimiento repetido; no se ha confirmado la clasificación ambiental, cubierta, conectores ni sellado del cable instalado.

- No jales, retuerzas, dobles fuerte, pises ni uses el CAT5 como asa.
- Sujeta la cubierta para que el peso del tendido no tire del sensor ni de la salida de caja.
- Antes de mover sonda/caja, cambia el equipo a OFF y anota canal, etiqueta y zona.
- No asumas pinout T568A/B: puede ser un arnés de señales, no un enlace Ethernet.
- Documenta los dos extremos y mide continuidad antes de volver a terminar un cable.
- La caja, prensaestopas, alivio de tensión, exposición a agua/UV y montaje exterior requieren inspección antes de instalar permanentemente.

## 5. Registro fotográfico y mediciones

Antes de mover conexiones, toma una foto general y acercamientos de las etiquetas/pines. Guarda versión privada completa y prepara una copia pública que oculte MAC, números de serie, contraseñas y claves API.

Para una inspección útil registra:

| Qué registrar | Evidencia recomendada |
|---|---|
| Batería y portapilas | Foto de etiqueta química/voltaje/capacidad, marcas +/− y ambos cables hasta el conector. |
| Switch y regulación | Foto de estado ON/OFF, módulo, entradas/salidas y conexiones antes de intervenir. |
| Divisor | Valores medidos de R1/R2, punto medio y GPIO ADC; tensión con multímetro en entrada de celda y ADC. |
| CAT5 | Entrada a caja, fijación contra tirón, terminación en ambos extremos y mapa conductor→señal. |
| Reapertura/cierre | Estado antes/después y confirmación de que cable no quedó presionado. |
| Resultado | Hora de encendido, primer reporte y verificación de API/web por sensor. |

## Referencias

- [Inventario de hardware](inventario-hardware.md)
- [Perfil Nodo 2 C3](nodo2-c3.md)
- [Perfil Nodo 4 WROOM](nodo4-wroom.md)
- [Manual técnico](administrador-tecnico.md)





