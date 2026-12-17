# Equipo: Gateway Waveshare ESP32-C5

Esta guía cubre únicamente la pasarela. Para los equipos que producen mediciones, consulta [Nodo 2 C3](nodo2-c3.md) y [Nodo 4 WROOM](nodo4-wroom.md). Los detalles compartidos de energía y cuidado del arnés están en [Alimentación y cableado](alimentacion-cableado.md).

> **Estado de evidencia:** la observación del 7-dic-2026 de anuncios de Nodo 4 no vinculado y C5 sin red es histórica. El 11-dic una corrida posterior sí confirmó lecturas SEN0193 A0 persistidas en Railway, pero no validó órdenes, todos los canales ni dashboard. Revisa la [cronología del Nodo 4](manual-evaluacion-sistema.md#3-pruebas-del-nodo-4-esp32-wroom-devkit--ads1115--sen0193--c5). El patrón LED descrito abajo viene del firmware y aún no tiene validación visual documentada.

## 1. Identificación del equipo

| Campo | Información registrada |
|---|---|
| Nombre operativo | Gateway / pasarela C5 |
| Placa | Waveshare ESP32-C5-WIFI6-KIT-N16R8 |
| Proyecto firmware | `firmware/gateway/` |
| Target ESP-IDF | `esp32c5` |
| Radio usada | ESP-NOW para recibir tramas de nodos; Wi-Fi para conectarse al router/API |
| Indicador del firmware | LED direccionable WS2812B, designador LED2, GPIO27 |
| Cable USB/fuente | Marca, modelo y capacidad no registrados |
| Antena/accesorios externos | No confirmados en fotos del equipo actual |

El modelo exacto y accesorios deben cotejarse con la serigrafía y etiqueta de la placa. No extrapoles revisiones de módulos C5 distintos.

## 2. Para qué sirve

El gateway hace de intermediario entre los nodos y los servicios centrales:

1. Recibe anuncios y paquetes de nodos por ESP-NOW.
2. Comprueba identidad, formato, manifiesto y asignaciones disponibles.
3. Mantiene una interfaz local para diagnóstico/configuración del gateway.
4. Si tiene Wi-Fi y credenciales válidas, envía lecturas y heartbeats a la API central.
5. Consulta comandos administrativos, autoriza su despacho por radio y reporta ACK cuando el nodo confirma.

```mermaid
sequenceDiagram
  participant N as Nodo (C3 o WROOM)
  participant G as Gateway C5
  participant W as Router Wi-Fi
  participant A as API central
  participant U as Aplicación web
  N->>G: Anuncio/lectura ESP-NOW
  G->>G: Validar identidad y mapping
  G->>W: Conexión Wi-Fi
  G->>A: Manifest, heartbeat, lecturas o ACK
  A->>U: Datos persistidos para consulta
```

La secuencia expresa el diseño del sistema, no prueba que todos los pasos funcionen en la placa actual. Un nodo candidato visto por radio todavía no está enrolado. El callback MAC no equivale a ACK de aplicación; HTTP 2xx tampoco demuestra que cada lectura se guardó.

## 3. Interfaz local frente a API central

| Interfaz | Dirección/rutas de referencia | Para qué sirve | Qué no demuestra |
|---|---|---|---|
| Panel local del gateway | AP local del dispositivo; raíz `http://192.168.4.1/` cuando el AP está disponible | Ver estado del C5, nodos locales, promedios, lecturas de diagnóstico y configuración local admitida por el build. | No equivale a la plataforma web ni prueba persistencia central. |
| API local del C5 | `http://192.168.4.1/api/` con rutas como `/nodes`, `/averages`, `/local-readings`, `/config/network` y `/config/battery` según versión | Consultar servicios locales y parámetros del gateway. | Sus recursos viven en el gateway; pueden no sobrevivir reinicio si el ajuste solo está en RAM. |
| API central | Prefijo configurado (frecuentemente `/api`) más rutas `/gateway/v1/...` y `/lecturas` | Enrolar, descargar manifest, reportar heartbeat, mandar lecturas y coordinar órdenes. | La ruta en el código local no demuestra que el mismo contrato esté desplegado. |

La URL, SSID y claves dependen de configuración local. No publiques secretos, claves `X-Gateway-Key` ni capturas que los revelen. Revisa el README de [`firmware/gateway/src/red/servidor_web/`](../../firmware/gateway/src/red/servidor_web/README.md) y la [guía de software/API](software-embebido-api.md) antes de cambiar rutas.

## 4. Qué significa LED2

El firmware dirige patrones por WS2812B LED2/GPIO27. La luz roja fija de alimentación de la placa es otro indicador. Los patrones son intención del código, no una observación física confirmada.

| Color/patrón esperado | Interpretación en firmware | No concluye por sí solo |
|---|---|---|
| Azul, pulso cada 2 s | Arranque | Que todos los periféricos inicializaron correctamente. |
| Ámbar, doble destello | Intento de conexión al router | Que haya obtenido IP o alcance a Internet. |
| Rojo, doble destello | Router desconectado; el AP local puede continuar | Que el C5 esté apagado. |
| Amarillo/ámbar, pulso cada 2 s | Router conectado, esperando respuesta del API | Que el API haya autenticado al gateway. |
| Morado fijo | Servicio local sin router o API central desactivado | Que funcione la API central. |
| Verde fijo | Hubo HTTP 2xx en últimos cinco minutos | Que todas las lecturas hayan sido aceptadas; revisa resultado por sensor/ítem. |
| Naranja, triple destello | Respuesta HTTP no exitosa | La causa exacta; revisar código y log. |
| Magenta, doble destello | Error de petición o respuesta 5xx | Que se perdió radio nodo↔gateway. |
| Cian, 180 ms | Entró una trama ESP-NOW | Que pasara validación o se procesara. |
| Azul claro, 180 ms | Comenzó petición HTTP | Que la solicitud tuviera éxito. |

Los destellos breves de radio/HTTP reemplazan temporalmente el estado sostenido. No conectes componentes a GPIO27: participa en el arranque del C5 según la nota de firmware.

## 5. Flujo de configuración y operación

```mermaid
flowchart TD
  P[Encender gateway] --> L{¿Router conectado?}
  L -->|No| AP[Usar AP/página local para diagnóstico]
  L -->|Sí| M{¿Manifest válido?}
  M -->|No| D[Revisar URL, ID, clave y vínculo central]
  M -->|Sí| R[Recibir/validar nodo ESP-NOW]
  R -->|Candidato| E[Enrolar y mapear desde API/web]
  R -->|Vinculado| Q[Encolar telemetría validada]
  Q --> H[Enviar HTTP y comprobar respuesta por lectura]
  H --> DB[Confirmar registro en API/BD y aplicación web]
```

El formulario local de CimaInvernadero envía `sensor_id`, `sensor_firmware_id` y `canal`, y el contrato los conserva. Guardar crea un mapping solicitado, pero no confirma que el cableado corresponda ni que el nodo lo haya aplicado. El flujo de acuse está detallado en la [guía de usuario de la plataforma](guia-usuario-plataforma.md#5-seguir-la-confirmacion-de-la-configuracion) y la [contrato API_GATEWAY_V1 de la rama test de CimaInvernadero](https://github.com/ClubTECLA/CimaInvernadero/blob/test/docs/API_GATEWAY_V1.md). El contrato y la aplicación web se mantienen en un repositorio separado; consulta sus archivos y despliegues por separado.

## 6. Prueba observada y límites

En la prueba física de radio del 7-dic-2026, el C5 recibió repetidamente avisos del ID técnico 4 y los clasificó candidato/sin vincular. La página local reportó cero vinculados, registro inválido y router desconectado. No se midieron sensores, no se recibió ACK `APPLIED`, no hubo manifiesto válido y no se confirmó API/BD/web. El informe completo está en [Nodo 4 + C5: recepción ESP-NOW](../../Pruebas/Resultados/Nodo4_C5_radio_2026-12-07.md).

El ensayo de ADS/SEN0193 del mismo día es separado y usó otra imagen; sus detalles están en [Nodo 4: ADS1115 y SEN0193](../../Pruebas/Resultados/Nodo4_SEN0193_2026-12-07.md). No mezclar los resultados ni asumir cuál imagen quedó grabada finalmente.

## 7. Ajustes de firmware y diagnóstico inicial

Antes de compilar o grabar:

1. Identifica serigrafía/revisión física del kit, puerto COM, commit, ESP-IDF y target `esp32c5`.
2. Confirma que `firmware/gateway/` sea el proyecto activo; usa una carpeta de build separada del nodo.
3. Revisa `menuconfig`, `sdkconfig.defaults` y archivos `*-local.h` sin publicar valores secretos.
4. Revisa URL base, ID del gateway y clave en entorno protegido; no los escribas en documentación pública.
5. Construye y registra hash/binario. Grabar firmware interrumpe pruebas y puede cambiar qué comportamiento hay en la placa.
6. Valida por separado: arranque, Wi-Fi, panel local, manifest, nodo vinculado, órdenes/ACK, ingestión API por lectura y aparición en web.

No llames “funcionamiento completo” a una recepción cian o un HTTP 2xx general. La cola local puede estar en RAM y perderse tras reinicio; verifica persistencia central.

## 8. Evidencia visual disponible

No hay una foto reciente y legible del C5 actual en su caja. La galería del [inventario de hardware](inventario-hardware.md) contiene fotos históricas del sitio que no permiten identificar placa o revisión. Para completar esta guía hacen falta tomas del frente y reverso del kit, etiqueta/modelo, alimentación y LED2 con una secuencia filmada y el build/fecha anotados. Oculta serie y MAC en la copia pública.

## Fuentes

- [README del gateway](../../firmware/gateway/README.md)
- [README de la aplicación del gateway](../../firmware/gateway/src/README.md)
- [Interfaz local del C5](../../firmware/gateway/src/red/servidor_web/README.md)
- [Guía de software embebido y API](software-embebido-api.md)
- [Manual técnico del administrador](administrador-tecnico.md)
- [Estado candidato](../../firmware/STATUS_CANDIDATO.md)

