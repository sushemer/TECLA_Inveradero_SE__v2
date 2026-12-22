# Actuadores del nodo

## LED de prueba del Nodo 4

El perfil de prueba del Nodo 4 habilita el LED en GPIO2, activo en alto, con sueño temporizado y pulso de 5 s. Compruebe el GPIO y la polaridad de su DevKit. El LED de alimentación de algunas placas no es controlable. Si necesita un LED externo, use una resistencia en serie de 330 Ω entre GPIO2 y GND, respetando la polaridad. GPIO2 interviene en el arranque del ESP32 clásico: compruebe que la carga externa no impida programarlo.

### Configuración en menuconfig

En «Configuración y comunicación del nodo TECLA» habilite «Actuador LED de prueba» y seleccione el GPIO y la polaridad. La duración del pulso se configura en segundos. Si habilita «Mantener el estado del LED durante el sueño», el ESP32 clásico retiene la salida mientras duerme. Un LED encendido consume batería durante ese tiempo. Al despertar la salida empieza apagada hasta recibir una política válida. En retención puede recuperar el estado anterior si la política no cambió; la siguiente lectura solicitada vuelve a evaluarlo.

En «Comunicación con el gateway», la cadencia inicial (30 s en el perfil de prueba) se usa antes de recibir una cadencia válida. El nodo conserva en NVS la última indicada por el gateway. Después, el gateway decide la cadencia según su configuración por batería o corriente. En su menuconfig se definen los valores de fábrica; la configuración guardada en la página local del gateway tiene prioridad. El modo de prueba rápida del gateway puede forzar 30 s en operativo. El LED se evalúa con cada lectura solicitada y válida. Su duración de pulso no cambia ese intervalo. Si el trabajo y el pulso terminan antes de la cadencia, el temporizador descuenta el tiempo activo. Si se supera la cadencia, espera un intervalo completo antes de reintentar.

### Preparación de la tarea

1. Actualice el backend y su migración de catálogo, después el gateway C5 y finalmente el Nodo 4. El nodo con LED anuncia una extensión del protocolo que el gateway anterior no entiende.
2. En la plataforma, agregue al Nodo 4 un actuador de tipo LED. Se admite un LED de prueba por nodo. Configure sus reglas con sensores del mismo nodo.
3. Para probar humedad del sustrato, elija un sensor y su dato de humedad. Seleccione activar por debajo, mínimo 20 %, máximo 35 %. Habilite el control automático. La regla se activa al llegar a 20 % o menos y se desactiva al llegar a 35 % o más. Entre ambos límites conserva su estado.
4. Con varias reglas (máximo cuatro), todas deben estar activas para encender el LED. Una lectura ausente o inválida apaga la salida. El modo manual usa el control de encendido cuando el actuador está operativo.
5. Revise el LED y el monitor serie del nodo. El firmware registra el resultado y los cambios de GPIO. El acuse de gestión confirma la recepción de la instrucción, no verifica eléctricamente el LED.

### Comportamiento y límites

El gateway descarga las reglas con el manifiesto y las envía al nodo al responder. Refresca el manifiesto cada 60 s y deshabilita el LED si pasan 180 s sin una sincronización válida. El nodo apaga la salida cuando falla la comunicación o deja de estar operativo. Los cambios pueden tardar hasta la siguiente sincronización y el siguiente ciclo del nodo.

Las reglas y la histéresis se conservan en memoria RTC durante el sueño temporizado y se descartan tras un arranque en frío. No se escriben en NVS. La retención del GPIO y el comportamiento físico deben verificarse en la placa. El estado mostrado en la web representa la configuración solicitada. No use este controlador para bombas, relés u otras cargas.
