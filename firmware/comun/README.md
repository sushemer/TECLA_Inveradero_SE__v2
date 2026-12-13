# Contratos compartidos
Aquí se definen datos y comportamiento puro que deben interpretarse igual en los nodos y el gateway. No se accede al hardware desde estos módulos.

## Contratos disponibles y ruta vigente

- `protocolo/tecla_protocol.h`: formato de radio heredado, conservado para compatibilidad con equipos antiguos. No es el contrato para compilar nodos nuevos; consulta su [nota de estado](protocolo/README.md).
- `../protocol/v3/`: formato de radio vigente compartido por los proyectos ESP-IDF activos. `v3` es un identificador técnico interno del formato, no la versión del sistema. Consulta la [especificación actual](../../docs/protocolo/03-protocolo-espnow.md).
- `operacion/modo_operacion.h`: enumera los roles `nodo`, `nodo_gateway` y `gateway`, las rutas de telemetría directa/API y ESP-NOW, y los indicadores de funciones generales por rol. El modo compilado actualmente es `nodo`; la función inline devuelve esa configuración, no inicializa servicios.
- `operacion/ciclo_nodo.h` y `ciclo_nodo.c`: controlador determinista del ciclo del nodo. Modela estados y eventos de despertar, gestión, muestreo, transmisión, ACK/NACK, timeout, reintentos y decisión de sueño. Conserva en contexto el frame serializado para que los reintentos reutilicen los mismos bytes, `boot_id` y secuencia. Es lógica pura comprobable en host: quien la integra sigue siendo responsable de temporizadores, radio, persistencia y autorización de batería/sueño.

## Cambios de contrato
Si cambia el formato binario vigente, actualiza emisores, receptores y pruebas en conjunto. No reutilices un campo con otro significado. Mantén el ciclo del nodo host-testable e independiente de ESP-IDF; revisa la [especificación de radio vigente](../../docs/protocolo/03-protocolo-espnow.md).
