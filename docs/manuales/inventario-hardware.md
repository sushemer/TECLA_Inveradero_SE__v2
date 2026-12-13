# Hardware del sistema: guía de navegación

Esta página es la puerta de entrada a las guías **separadas por equipo**. Cada una explica qué hace, qué componentes contempla, cómo se conectan según el perfil y qué evidencia tenemos. La guía común de alimentación cubre batería, colores de cables y cuidados del SEN0193/CAT5.

> **Importante:** las guías describen perfiles de firmware y pruebas de banco, no certifican que todos los componentes estén actualmente instalados en una unidad de campo. El montaje permanente sigue pendiente de inspección. Revisa el estado de evidencia al inicio de cada documento antes de usar una tabla como guía de conexión.

## Mapa del sistema

Los nodos miden y transmiten por ESP-NOW; el gateway administra la recepción y, cuando tiene red y enrolamiento válidos, comunica con la API. La ruta API → web es la arquitectura del sistema, pero todavía no hay una prueba física extremo a extremo documentada.

```mermaid
flowchart LR
  subgraph N2[Perfil de nodo ambiental · C3]
    DHT[DHT22]
    LUX[VEML7700]
    C3[ESP32-C3]
    DHT --> C3
    LUX --> C3
  end
  subgraph N13[Perfil Nodo 1/3 · C3]
    DHT13[DHT22]
    C313[ESP32-C3]
    DHT13 --> C313
  end
  subgraph N4[Perfil de nodo de suelo · WROOM]
    SEN[SEN0193]
    ADC[ADS1115]
    W[ESP32-WROOM]
    SEN --> ADC --> W
  end
  C3 -. perfil por verificar .-> G[Gateway ESP32-C5]
  C313 -. perfil por verificar .-> G
  W -. recepción parcial probada .-> G
  G -. API/Internet pendiente de extremo a extremo .-> API[API y base de datos]
  API --> WEB[Aplicación web]
```

Nodo 2 y Nodo 4 son perfiles alternativos de firmware; el dibujo no significa que ambos estén montados en la misma caja. El gateway no alimenta los nodos ni convierte su estado administrativo en un apagado físico.

## Selecciona la guía del equipo

| Equipo | Guía independiente | Resumen de su función | Evidencia actual |
|---|---|---|---|
| Gateway | [Gateway Waveshare ESP32-C5](gateway-c5.md) | Recibe ESP-NOW, mantiene registro/manifiesto local, muestra diagnóstico y contiene el cliente de red/API. | Recepción de anuncios de un nodo no vinculado probada parcialmente. Internet, manifiesto válido, órdenes y API extremo a extremo pendientes. |
| Nodo 1 y Nodo 3 | [Perfil ESP32-C3 con DHT22](nodo1-y-3-c3.md) | Mismo perfil C3; DHT22 en GPIO4 por defecto. Nodo 1/3 es la selección de identidad en el proyecto de banco, no un pinout distinto. | El perfil/default está documentado en firmware y banco; falta evidencia física individual de cada unidad y del build grabado. |
| Nodo 2 | [Nodo ambiental ESP32-C3](nodo2-c3.md) | Perfil de DHT22, VEML7700 y lectura de batería por divisor ADC. | Perfil de software y circuito de referencia; no hay prueba física completa del perfil registrada aquí. |
| Nodo 4 | [Nodo de suelo ESP32-WROOM](nodo4-wroom.md) | Perfil de ADS1115 y entradas analógicas SEN0193. | Prueba física parcial de ADS/SEN0193 y una prueba separada de radio el 7-dic-2026. |
| Alimentación y conexiones | [Batería, alimentación y cableado](alimentacion-cableado.md) | Ruta eléctrica de referencia, polaridad, cambio de pila y precauciones del CAT5. | Esquema y descripciones del usuario; cableado y batería de la unidad actual por inspeccionar. |

## Comparación rápida

| Tema | Nodo 1/3 — C3 | Nodo 2 — C3 | Nodo 4 — WROOM | Gateway — C5 |
|---|---|---|---|
| Papel | Medición de aire; Nodo 1 y 3 comparten el perfil | Medición ambiental con luz | Medición de sustrato | Puente local entre nodos y servicios web |
| Procesador/placa descrita | ESP32-C3 SuperMini | ESP32-C3 SuperMini | ESP32-WROOM-32 DevKit V1 | Waveshare ESP32-C5-WIFI6-KIT-N16R8 |
| Sensores/periféricos | DHT22; divisor ADC si está instalado y habilitado | DHT22, VEML7700; divisor de batería como perfil | ADS1115 + SEN0193 A0–A3; divisor de batería de prueba | Radio ESP-NOW, Wi-Fi, LED WS2812B LED2 |
| Pines/bus de referencia | DHT DATA GPIO4; divisor ADC1_CH0/GPIO0; no usa I²C en perfil base | DATA GPIO4; I²C SDA5/SCL6; luz 0x10; batería ADC1_CH0/GPIO0 | I²C SDA32/SCL33; ADS1115 0x48; batería ADC1_CH6/GPIO34 por defecto | WS2812B LED2 GPIO27 según placa/configuración de firmware |
| ¿Se midió físicamente? | La configuración/perfil está en banco; montaje e imagen actual pendientes | Perfil completo pendiente | Lecturas parciales en ensayo | Recibió anuncios ESP-NOW; lo demás se informa por separado |

La imagen editable `imagenes/pines-por-perfil.svg` resume Nodo 2 y Nodo 4. El pinout independiente de Nodo 1/3 está en [`imagenes/pines-nodo1-y-3.svg`](imagenes/pines-nodo1-y-3.svg) y en su [guía por equipo](nodo1-y-3-c3.md). Ninguna imagen representa el conector visto desde un lado específico ni confirma el arnés instalado; abre primero la guía del nodo correspondiente.

## Fotos y diagramas que hay hoy

Las fotos siguientes son registros históricos de Taller 1. Se muestran para dar contexto del invernadero y de un tendido antiguo, no para identificar el hardware actual. Las fotos claras de placas, caja abierta, batería, etiquetas y sondas siguen pendientes.

<figure>
  <img src="../Talleres/Taller_1/imgs/Foto_1_Invernadero.jpeg" alt="Vista exterior del invernadero" width="520">
  <figcaption><strong>Contexto del invernadero, Taller 1.</strong> La imagen muestra el edificio; no identifica posiciones actuales de sensores ni zonas.</figcaption>
</figure>

<figure>
  <img src="../Talleres/Taller_1/imgs/Foto_2_ESP32.jpg" alt="Imagen histórica con objeto negro y elemento azul de identificación incierta" width="420">
  <figcaption><strong>Imagen histórica con identificación incierta.</strong> El nombre del archivo menciona ESP32, pero no se distingue una placa ni modelo en la foto.</figcaption>
</figure>

<figure>
  <img src="../Talleres/Taller_1/imgs/Foto_3_Sensor.jpg" alt="Tendido de cable exterior sujeto a una estructura y conector claro" width="420">
  <figcaption><strong>Tendido antiguo en una estructura.</strong> No permite identificar pinout, sensor, cable CAT5 ni protección ambiental.</figcaption>
</figure>

El [diagrama de alimentación del Nodo 2](imagenes/referencia-alimentacion-nodo2.png) es una composición de referencia de componentes y conexiones, no una fotografía de la unidad montada. El diagrama de hardware del Taller 8 describe una propuesta antigua con más nodos y actuador; no usarlo como topología vigente.

## Qué fotos faltan para completar el “as built”

Para que las guías describan el equipo real y no solo los perfiles de código, hacen falta fotos del mismo conjunto y fecha:

1. Equipo completo cerrado, frente y reverso, con una etiqueta temporal como `EQ-01`.
2. Interior de la caja antes de mover ningún cable; una toma general y acercamientos de cada módulo.
3. Ambas caras del C3, WROOM y C5 con modelo/serigrafía legible; ocultar serie y MAC en copias públicas.
4. Sensores DHT22, VEML7700, ADS1115 y cada sonda SEN0193 con etiqueta del canal físico (`N4-A0`, etc.).
5. Batería y portapilas con química/capacidad impresa, signos de polaridad, switch y terminales identificados.
6. Regulador y divisor de batería con marcas VIN/VOUT/GND y ruta del punto medio ADC.
7. Entrada y salida del CAT5, fijación contra tirones y correspondencia medida de cada conductor.
8. Caja instalada en el sitio, orientación, distancia a agua y posición/profundidad de cada sonda.
9. Video corto del LED2 del C5 durante arranque, red, error y recepción de radio, anotando firmware y fecha.

No se debe abrir ni intervenir una caja únicamente para obtener fotos si no se tienen autorización y condiciones seguras. Si la polaridad no se ve claramente, no energizar por prueba y error; sigue la guía común de [alimentación y cableado](alimentacion-cableado.md).

## Fuentes y resultados

- [Manual de administración técnica](administrador-tecnico.md): mantenimiento de firmware/API y operación de banco.
- [Guía del software embebido/API](software-embebido-api.md): módulos, protocolo y rutas HTTP.
- [Estado candidato](../../firmware/STATUS_CANDIDATO.md): qué está implementado y qué se ha probado.
- [Resultados de pruebas físicas](../../Pruebas/Resultados/README.md): Nodo 4 + C5, con dos ensayos separados.
- [Política de medición](../../firmware/nodo/src/sensors/MEASUREMENT_POLICY.md): conversión, calibración y límites.

**Límite global:** la prueba Nodo 4 de radio sin sensores y la prueba ADS/SEN0193 usaron imágenes distintas. Ninguna validó API/base de datos/web extremo a extremo ni la instalación exterior.
