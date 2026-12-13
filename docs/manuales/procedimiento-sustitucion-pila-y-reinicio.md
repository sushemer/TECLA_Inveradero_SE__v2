# Procedimiento para apagar, sustituir la pila y reiniciar un nodo

**Para:** mantenimiento de nodos con batería.  
**Límite:** los circuitos Proteus y pinouts de este repositorio son referencias. No identifican por sí solos la batería, el switch, la ruta USB ni el cableado de la unidad instalada. Los pasos marcados **Confirmar en la unidad** requieren inspección antes de ejecutarse.

## Preparación

- Identifica el nodo y registra hora, último reporte, estado y versión/build conocidos. Mantén el gateway encendido para poder observar el regreso del nodo.
- Ten a la vista el perfil que corresponda: [Nodo 1/3](nodo1-y-3-c3.md), [Nodo 2](nodo2-c3.md) o [Nodo 4](nodo4-wroom.md), además del [cableado de alimentación](alimentacion-cableado.md) y el diagrama de esa unidad.
- Confirma físicamente qué batería lleva: etiqueta, química, formato, especificación y polaridad; sigue sus cables hasta el portapilas/conector y la placa. **No se debe elegir una pila solo por tamaño o color del cable.**
- **Confirma en la unidad** que el switch corta la ruta de batería y ubica todas las fuentes: USB, batería, programador u otra alimentación. La función de aislamiento del switch y un punto de medición seguro no están comprobados para todas las unidades.
- No empieces si falta etiqueta o polaridad, la batería está hinchada, caliente, dañada o con fuga, hay humedad/corrosión, o la batería está soldada directamente y no hay un procedimiento de trabajo desenergizado validado. Escala a una persona técnica.

## Pasos

### 1. Detener y verificar que el nodo quedó apagado

1. Guarda la observación y deja de enviar cambios desde la plataforma. **INACTIVO, reset y deep sleep no son cortes físicos de alimentación.**
2. Si hay un cable USB conectado, desconéctalo del nodo. Desconecta también cualquier otra alimentación externa identificada. No uses USB y batería al mismo tiempo durante este procedimiento.
3. Con USB y otras fuentes externas retiradas, pon en OFF el switch físico **solo si ya se confirmó que interrumpe la batería**.
4. Comprueba que cesaron los indicadores y la actividad local. La web puede conservar el último dato; la ausencia de nuevos reportes también puede deberse a sueño o radio, por lo que ninguna de esas señales prueba por sí sola que no haya tensión.
5. Antes de abrir o tocar conexiones, una persona que sepa medir el circuito debe confirmar ausencia de tensión en un punto de la placa identificado para ese fin. Este manual no especifica un punto ni un voltaje de prueba. Si no se puede identificar y comprobar, **no retires la pila**.

### 2. Retirar y reemplazar la batería

1. Trabaja con la unidad seca, estable y sobre una superficie no conductora; aparta objetos metálicos. Fotografía la batería, sus marcas de polaridad, el portapilas/conector y el recorrido de los cables antes de moverlos.
2. Con la alimentación aislada y verificada, abre la caja sin tirar del arnés. No cortes ni desueldes cables como parte de este procedimiento.
3. Retira la celda por el portapilas diseñado para ello o desconecta el conector sujetando su cuerpo, si la unidad efectivamente tiene uno. No tires de los cables, no fuerces el conector y no hagas puente entre los contactos.
4. Coloca una batería que cumpla la especificación confirmada de esa unidad, respetando las marcas `+` y `−` del portapilas y la batería. No te guíes por el color del cable. No mezcles celdas ni improvises adaptadores.
5. Antes de cerrar, comprueba visualmente que no quedó metal suelto, conductor pellizcado, contacto invertido ni cable expuesto que pueda tocar otro contacto. Si algo no coincide con la foto o las etiquetas, retira las manos y pide revisión técnica.
6. Cierra la caja antes de volver a energizar.

### 3. Reconectar y verificar el arranque y la comunicación

1. Elige **una sola fuente** para esta comprobación. Para probar con batería, deja USB desconectado y enciende mediante el switch cuya función ya se verificó. Para una prueba por USB, primero debe estar desconectada la batería; usa solo la entrada USB prevista por la placa identificada.
2. Observa que el nodo inicia sin calentamiento, olor, ruido ni indicación persistente de falla. Si aparece cualquiera de esas señales, corta la fuente mediante el medio validado y escala; no pruebes la otra fuente.
3. Comprueba que reaparece con la identidad esperada en el gateway y que llega un heartbeat/reporte nuevo. Después confirma una lectura nueva del sensor y su hora; que siga visible una lectura antigua no demuestra que el nodo volvió a comunicar.
4. Si el nodo duerme, espera la siguiente ventana de reporte documentada para **esa unidad/build**. No hay un tiempo de espera general establecido aquí. Si vence esa ventana sin heartbeat/lectura nueva, apaga con el medio validado y solicita diagnóstico.
5. Comprueba que se conservaron identidad y configuración. No borres NVS ni uses `erase_flash` para sustituir la pila. La lectura de batería reportada es solo diagnóstico hasta contrastarla con una medición válida.

## USB, batería y circuito de alimentación

| Fuente/modo | Qué permite afirmar la documentación | Acción segura en este procedimiento |
|---|---|---|
| Batería | Los circuitos de referencia muestran una celda, un switch SPST y un TPS63020. No prueban que la unidad instalada use esa misma ruta ni que el switch la aísle por completo. | Usar batería solo después de identificar celda, polaridad y switch en la unidad. |
| USB | Los esquemas Proteus consultados no muestran una entrada USB ni una ruta desde USB a la batería. El pinout de la unidad instalada no establece aquí cómo se combinan sus fuentes. | No conectar USB mientras la batería esté conectada hasta validar el esquema y medir la placa real. USB no se considera cargador de la batería. |
| USB + batería | No hay evidencia de diodos, conmutación de fuentes, protección de retorno ni cargador para la unidad actual. El riesgo de retroalimentación no se puede resolver solo con estos archivos. | No usar ambas fuentes a la vez. No cargar la batería a través del nodo/USB. |
| Divisor resistivo | El diseño de referencia usa R1/R2 para llevar una fracción de la tensión de batería a una entrada ADC y medirla. No es un circuito de carga. Los valores, el pin y el cableado reales deben confirmarse. | No deducir carga, polaridad o seguridad de una lectura ADC. No puentear ni usar el punto medio como alimentación. |
| TPS63020 | Aparece como regulador buck-boost en el circuito de referencia/simulación. Ese modelo no incluye la ruta USB de la placa instalada ni demuestra aislamiento de fuentes. | Tratarlo como parte de la regulación del diseño de referencia, no como cargador ni como garantía contra retroalimentación. |

La simulación Proteus incluye una batería de prueba, switch, divisor de referencia y el modelo TPS63020; el archivo SPICE describe el convertidor bajo una carga de prueba. No es una prueba del cableado físico, del comportamiento USB ni de la combinación de fuentes. Consulta [alimentación y cableado](alimentacion-cableado.md) y los perfiles de [Nodo 2](nodo2-c3.md) y [Nodo 4](nodo4-wroom.md).

Para distinguir qué fuente se está usando, comprueba físicamente qué cable está conectado y sigue su ruta hasta la placa. No hay un indicador documentado que lo determine por software: una lectura del divisor solo informa sobre la batería conectada a ese divisor y no prueba qué fuente sostiene el riel de la placa. Para una verificación funcional, conecta solo la fuente identificada.

## Si el nodo sigue encendido

- Si desconectaste USB pero el equipo sigue activo, puede estar alimentado por la batería u otra fuente. Acciona el switch solo si se confirmó que corta esa ruta.
- Si permanece activo con el switch en OFF, o no sabes qué fuente sigue conectada, **no abras la caja ni retires/desconectes la batería**. No cortes cables ni pruebes un cortocircuito para apagarlo. Retira únicamente fuentes externas que puedas identificar y desconectar sin tocar conductores; luego pide a una persona técnica que ubique el punto de aislamiento.
- Si la batería o la placa se calienta, se hincha, huele, humea o muestra daño, no la manipules ni la vuelvas a energizar; aleja a las personas y aplica el protocolo local para incidentes con baterías.

## Errores que evitar

- Usar `INACTIVO`, reset o deep sleep como si fueran un apagado eléctrico.
- Sacar o conectar la batería mientras USB u otra fuente mantiene la placa energizada.
- Invertir polaridad, confiar en los colores de los cables, puentear contactos, cortar o desoldar la batería energizada.
- Cargar una celda a través del USB del nodo, asumir que el divisor carga la batería o que el TPS63020 evita la retroalimentación.
- Borrar NVS o regrabar firmware para resolver un problema de alimentación.
- Dar por bueno un reporte viejo, un porcentaje de batería del ADC o una ausencia de LED como prueba única de funcionamiento/apagado.

## Qué está documentado y qué falta comprobar

**Documentado en archivos:** perfiles y pinouts de referencia; circuito de referencia de Nodo 2 con batería/switch/TPS63020/divisor; circuito SPICE del regulador; diferencia entre estado administrativo y corte físico; telemetría/heartbeat como evidencia de comunicación.

**Pendiente en cada unidad física:** identidad y especificación de la celda instalada; polaridad y continuidad del arnés; si el switch interrumpe toda alimentación de batería; recorrido de USB, protección de retorno y presencia de cargador; posibles fuentes adicionales; punto de medición sin tensión; build/intervalo de reporte actualmente instalado. Hasta confirmar esos puntos, este documento sirve para preparar y detener el trabajo de forma segura, pero **no autoriza retirar una batería soldada ni combinar USB y batería**.

Fuentes: [Alimentación, batería y cableado](alimentacion-cableado.md), [Nodo 2 C3](nodo2-c3.md), [Nodo 4 WROOM](nodo4-wroom.md), `Circuito/Invernadero_Nodo2_TPS63020.pdsprj`, `Circuito/Invernadero_Nodo4_TPS63020.pdsprj` y `Circuito/TPS63020_Node13.cir`.
