# Nodo 1 y Nodo 3 — perfil ESP32-C3 con DHT22

Esta guía documenta los perfiles numerados **Nodo 1** y **Nodo 3**. En el proyecto de banco `Pruebas/Prueba_3` comparten la misma placa objetivo (ESP32-C3 SuperMini), el mismo sensor (DHT22) y los mismos pines predeterminados. La opción de Nodo 3 cambia el ID de prueba; **no cambia el cableado ni asigna pines distintos**.

> **Alcance de la evidencia:** el perfil y sus valores predeterminados están en el código y en la configuración ESP-IDF. Eso no confirma que la unidad física actual tenga exactamente ese arnés, que use esa revisión de placa ni que sea la imagen que está grabada. Antes de conectar o mover cables, coteja la placa y el build reales.

## Identificación rápida

| Nodo lógico | Placa/perfil de referencia | Sensores del perfil | Diferencia entre ambos |
|---|---|---|---|
| Nodo 1 | ESP32-C3 SuperMini, perfil C3 sin VEML7700 | DHT22; medición del divisor de batería según configuración | ID de nodo 1. |
| Nodo 3 | ESP32-C3 SuperMini, perfil C3 sin VEML7700 | El mismo DHT22 y perfil eléctrico que Nodo 1 | ID de nodo 3; no tiene un pinout diferente. |

No confundas el número lógico del nodo con el modelo/revisión de la placa, el `firmware_node_id` provisionado en el firmware operativo ni el ID SQL de la aplicación web. En el proyecto de prueba el selector de Nodo 3 solo cambia el ID de esa prueba. En el firmware operativo, la identidad técnica se provisiona por separado y el número del nodo no selecciona por sí mismo los sensores.

## Pines de referencia

![Diagrama de pines de referencia de los nodos 1 y 3](imagenes/pines-nodo1-y-3.svg)

| Señal | ESP32-C3 de referencia | Cuándo aplica | Notas |
|---|---|---|---|
| DHT22 DATA | GPIO4 | Nodo 1 y Nodo 3; activo en el perfil DHT22 | Es el pin de datos bidireccional. Puede cambiarse en `menuconfig`; el cable DATA físico debe coincidir con el valor del build. |
| DHT22 VCC | Riel de alimentación de la unidad; no es un GPIO | Si el DHT22 está montado | El voltaje y el color del conductor se confirman en el esquema/arnés real. No conectarlo a GPIO4. |
| DHT22 GND | GND común; no es un GPIO | Si el DHT22 está montado | Comparte referencia de tierra con la placa. Identifica GND por esquema/continuidad, no solo por color. |
| Punto medio del divisor de batería | ADC1_CH0 / GPIO0 por defecto en el firmware operativo C3 | Solo si la unidad tiene divisor y la opción de lectura está habilitada | El firmware operativo habilita la lectura por defecto; puede deshabilitarse o cambiarse. El perfil de banco `Pruebas/Prueba_3` deja la lectura del divisor desactivada por defecto; si se activa, el default C3 también es GPIO0/ADC1_CH0. No energices el punto medio sin confirmar resistencias, polaridad y continuidad. |
| I²C SDA/SCL | GPIO5 / GPIO6 como defaults C3 | No se usan para el perfil base de Nodo 1/3, que solo incluye DHT22 | Son defaults del bus compartido para sensores I²C opcionales; no conectes un sensor solo porque existan esos pines. |

El divisor de referencia usa R1 de 220 kΩ entre batería positiva y punto medio, y R2 de 100 kΩ entre punto medio y GND. Son valores de diseño/configuración, no una inspección del componente instalado. La química de la celda y el voltaje deben cotejarse con la etiqueta y el circuito de la unidad.

## Cómo confirmar la configuración que estás usando

### Firmware operativo

El proyecto operativo está en `firmware/nodo/`. Para el target C3, el default del DHT22 es GPIO4. La lectura del divisor de batería está habilitada por defecto en Kconfig, usa ADC1_CH0/GPIO0 y tiene valores de referencia R1 = 220 kΩ y R2 = 100 kΩ. Estas opciones se pueden sobrescribir en el archivo de configuración del build, por lo que no basta con leer los defaults para identificar una placa ya programada.

La identidad del nodo se guarda/provisiona separada del perfil eléctrico. Revisar `TECLA_ID_NODO` en un header heredado no identifica por sí solo el equipo de radio actual ni sustituye la provisión del `firmware_node_id`.

### Proyecto de banco `Pruebas/Prueba_3`

Es un proyecto de ensayo separado; no compila automáticamente la aplicación operativa. Su menú selecciona el perfil C3 de Nodo 1 o 3 y permite activar la opción “Identificar este C3 como nodo 3”. El GPIO inicial de DATA es 4. SDA/SCL tienen defaults 5/6 para C3, pero no participan en el perfil 1/3 sin periféricos I²C. La lectura de batería está desactivada de inicio; si se activa, el canal ADC predeterminado en C3 es GPIO0/ADC1_CH0 y se puede elegir otro canal disponible.

No uses el `sdkconfig` de una prueba para afirmar qué quedó grabado en una unidad operativa. Antes de flashear, conserva la configuración, confirma la tarjeta objetivo/puerto y verifica la continuidad del arnés.

## Ruta de señal del DHT22

```text
DHT22 DATA ───────── GPIO4 (default) del ESP32-C3
DHT22 VCC  ───────── riel de alimentación verificado de la unidad
DHT22 GND  ───────── GND común verificado
```

El dibujo resume señales y no especifica el orden físico de pines de una carcasa ni los colores del arnés. Consulta el pinout impreso del sensor exacto y el esquema de la unidad antes de conectar; los módulos y cables pueden tener orden distinto.

## Notas de instalación y lectura

- El DHT22 mide temperatura y humedad relativa del aire; no mide humedad del sustrato.
- Respeta el intervalo mínimo de lectura configurado para el driver. El proyecto de banco valida al menos 3 s cuando DHT22 está habilitado; el ciclo real puede ser más largo por política de muestreo/sueño.
- No atribuyas una lectura ausente a un GPIO equivocado sin revisar primero alimentación, GND común, DATA, sensor seleccionado y hora del siguiente despertar.
- El divisor solo estima voltaje/porcentaje si la opción está habilitada, el divisor existe y sus valores/calibración son correctos. No es una lectura directa de capacidad restante.
- La presencia de la opción en el firmware no significa que Nodo 1 o Nodo 3 tengan el divisor instalado en la unidad física actual.

## Evidencia pendiente para cerrar el as-built

Para cada unidad por separado, obtener fotos nítidas de la cara superior/inferior de la placa, marca/revisión del C3, DHT22 y etiquetas, portapilas/divisor si existe, y conectores/cables completos. Registrar continuidad de DATA a GPIO4 y GND/VCC, además del target, commit y configuración del firmware realmente grabado. Hasta tener esa evidencia, este documento es un pinout de referencia de software, no un plano certificado del montaje.

## Fuentes del repositorio

- `Pruebas/Prueba_3/README.md` y `Pruebas/Prueba_3/main/Kconfig.projbuild`: perfiles de banco, selección Nodo 1/3 y defaults configurables.
- `Pruebas/Prueba_3/main/configuracion/configuracion_prueba.c`: relación perfil/ID y selección de GPIO ADC.
- `firmware/nodo/src/Kconfig.projbuild`: defaults del firmware operativo.
- `firmware/nodo/src/configuracion/configuracion_sensores.h`: GPIO DHT22, I²C y conflictos de pines por target.
- [Alimentación y cableado](alimentacion-cableado.md), [inventario de hardware](inventario-hardware.md) y [guía del software embebido/API](software-embebido-api.md).
