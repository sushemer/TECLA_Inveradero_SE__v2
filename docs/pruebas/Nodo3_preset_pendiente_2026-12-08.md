# Nodo 3: preset pendiente de validación física

**Estado:** pendiente. `firmware/nodo/sdkconfig.install-node3` conserva los valores del candidato existente y solo lleva una marca de estado. No es un preset autorizado para compilar/grabar hasta resolver el pinout.

## Nota de vigencia (14-dic-2026)

Los 600 s descritos abajo corresponden al artefacto histórico del 8-dic-2026; no son el valor inicial vigente. Kconfig usa 30 s como respaldo si NVS no contiene una cadencia válida. Tras recibir una orden válida, el nodo guarda el intervalo del gateway; una configuración ya persistida no cambia solo por editar Kconfig. La discrepancia de pines de este informe sigue siendo una observación histórica y no debe resolverse sin revisar la unidad física.
## Evidencia local cotejada

- El artefacto existente `firmware/nodo/build-install-node3-20261208/config/sdkconfig.h` declara target ESP32-C3, DHT22 activo en GPIO5, divisor activo con ADC channel 4, resistencias 220000/100000 Ω y ventana inicial de gateway de 600 s.
- `firmware/nodo/sdkconfig.install-node3` además selecciona ESP-NOW, STA del gateway `D0:CF:13:E2:48:50` y `CONFIG_TECLA_NODE_TIMER_DEEP_SLEEP=y`. Estos son valores del candidato/configuración, no una lectura de la placa ni prueba de imagen grabada.
- `docs/manuales/nodo1-y-3-c3.md` declara para Nodo 1/3 DHT22 en GPIO4 y el ADC C3 por defecto en ADC1_CH0/GPIO0. El mismo manual aclara que es referencia de software y que la continuidad física debe comprobarse.
- Por lo tanto, el pinout del candidato no coincide con la referencia documentada: DHT22 GPIO5 vs GPIO4; batería ADC channel 4 vs el default ADC1_CH0/GPIO0. GPIO5 también aparece en el manual como SDA C3 para periféricos I²C opcionales. No hay evidencia local suficiente para decidir cuál describe el arnés físico de esta unidad.

## Identidad y API

- ID de nodo, `firmware_node_id`, MAC real del Nodo 3 y asociación a gateway pertenecen a la identidad/asignación y se mantienen fuera del perfil eléctrico. No se agrega identidad al preset ni se crea vínculo temporal.
- Confirmación directa del chat de origen (8-dic-2026): el API público de producción muestra el registro Nodo 3 y el componente DHT22 (sensor SQL 4), sin vínculo al gateway porque falta la MAC real del Nodo 3. Se conserva esa asignación y no se hizo ninguna escritura de producción.

## Paso que falta

1. Leer/imprimir la MAC STA real del Nodo 3 en su placa y cotejarla con la unidad que se va a instalar. No se debe inferir de `D0:CF:13:E2:48:50`, que corresponde al C5 gateway indicado en el candidato.
2. Inspeccionar placa, DHT22 y divisor; verificar continuidad DATA y punto medio ADC con el ESP32-C3. Resolver GPIO5/GPIO4 y ADC channel 4/GPIO0 con evidencia del arnés/esquema.
3. Con la MAC STA real y el pinout resueltos, el usuario puede decir “listo, hágalo”. Ejecutar solo el vínculo faltante Nodo 3–gateway; conservar intactos el registro Nodo 3 y DHT22 sensor SQL 4. No crear un vínculo temporal ni cambiar otras asignaciones.

Hasta completar estos puntos, no compilar, flashear, borrar NVS ni poner la placa en sueño/despertarla. La copia del preset previo está en `backups/node3-preset-pending-20261208-124022/sdkconfig.install-node3`.