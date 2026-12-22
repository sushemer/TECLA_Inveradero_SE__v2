# Manual de evaluación del sistema de monitoreo de invernadero

**Corte documental:** 14 de diciembre de 2026.  
**Repositorio:** TECLA_Inveradero_SE__v2, rama local test con cambios sin publicar.  
**Alcance:** guía integrada para explicar arquitectura, operación y evidencia. No es certificado de instalación ni validación metrológica.

## Resumen ejecutivo

El sistema separa sensores y nodos ESP32, un gateway ESP32-C5, una API/base de datos y una aplicación web. El firmware candidato contiene módulos para adquirir lecturas, gestionar modos, dormir/despertar, intercambiar mensajes por ESP-NOW y comunicarse por HTTP desde el C5. La presencia de código no demuestra que una opción esté en el binario, que ese binario esté grabado en una unidad ni que una lectura sea correcta.

La evidencia de telemetría persistida más completa sigue siendo una prueba de banco del 11-dic-2026: Nodo 4 ESP32-WROOM, despierto y con periodo de prueba de 30 s, envió SEN0193 A0 al C5; se observaron 11 ciclos consecutivos y nuevas lecturas porcentuales en Railway. La cola del C5 permaneció en cero y no se observaron descartes. El informe cuestiona la calibración porque la sonda descrita como seca elevó su porcentaje de 0 a aproximadamente 4.29 %. El 13-dic el panel local volvió a recibir A0/A3 y la web mostró el acuse del gateway y revisiones actuales del nodo, pero no hubo telemetría nueva después del arranque actual del C5; por eso la cadena estable de telemetría/modos sigue abierta. La batería no produjo porcentaje válido.

Por tanto, el resultado es **integración física parcial hasta persistencia en API**, no liberación del sistema completo ni prueba agronómica. En una verificación local posterior del 12-dic se reportaron pruebas unitarias/API y frontend aprobadas, build web y build aislado del C5; esos resultados no agregan evidencia de despliegue o placas. Véanse [estado del candidato](../../firmware/STATUS_CANDIDATO.md) y el [informe del 11-dic](../../Pruebas/Resultados/Nodo4_C5_API_2026-12-11.md).

## Cómo evaluar el nivel de evidencia

| Nivel | Qué significa | Evidencia necesaria |
|---|---|---|
| Implementado | El código/modelo existe en la rama examinada. | Fuentes/configuración y revisión del target que las compila. |
| Compilado | Un build terminó para un chip, perfil y configuración. | Log, versión IDF, target, commit/configuración y hash del binario. |
| Flasheado | Ese binario se escribió en una placa concreta. | Puerto/placa, fecha, partición, resultado de escritura y estado de NVS. |
| Probado en banco | Hubo lectura/transmisión medible durante una corrida. | Placa, cableado, condiciones, lecturas/logs y límites. |
| Probado desplegado | Dato verificado en el entorno de despliegue. | Versión/URL/fecha, respuesta API, ID persistido y vista autenticada si se afirma presentación web. |

Los estados son acumulativos solo para la misma combinación de código, configuración, placa y corrida. Un informe histórico no prueba que su imagen siga instalada hoy.

## Fuentes y navegación

- [Auditoría documental, actualizada al 14-dic-2026](auditoria-documental-2026-12-12.md), [índice de manuales](README.md), [mapa del repositorio](../arquitectura/00-mapa-del-repositorio.md) y [estado del firmware](../../firmware/STATUS_CANDIDATO.md).
- Manuales por equipo: [administrador técnico](administrador-tecnico.md), [inventario](inventario-hardware.md), [gateway C5](gateway-c5.md), [Nodo 1/3 C3](nodo1-y-3-c3.md), [Nodo 2 C3](nodo2-c3.md), [Nodo 4 WROOM](nodo4-wroom.md), [alimentación y cableado](alimentacion-cableado.md).
- Software y arquitectura: [software embebido/API](software-embebido-api.md), [arquitectura del firmware](../arquitectura/01-arquitectura-del-firmware.md), [modos/comunicación](../arquitectura/03-modos-operativos-y-comunicacion.md), [identidad/enrolamiento](../arquitectura/04-identidad-enrolamiento-perfiles.md), [protocolo ESP-NOW](../protocolo/03-protocolo-espnow.md).
- Evidencia: [resultados y respaldos](../../Pruebas/Resultados/README.md), [pruebas](../pruebas/README.md), [informe Nodo 4: telemetría, modos y confirmaciones (13-dic)](../../Pruebas/Resultados/Nodo4_modos_y_confirmaciones_2026-12-13.md).
- Organización: [catálogo de builds](../../firmware/BUILD_CATALOG.md), [estructura del repositorio](../estructura-repositorio.md) y [guía de respaldos](../guia-respaldos.md).
- Contrato y guía web consultados también en el checkout local hermano `CimaInvernadero/docs/API_GATEWAY_V1.md` y `CimaInvernadero/docs/manuales/plataforma-web-api.md` (rama local `test`, con cambios sin publicar). La [copia pública en GitHub](https://github.com/ClubTECLA/CimaInvernadero/blob/test/docs/API_GATEWAY_V1.md) puede ir detrás del checkout. Ninguna de estas fuentes demuestra qué versión está desplegada.

## 1. Plataforma web, API y datos

### Avisos por correo

El código local de CimaInvernadero incluye suscripciones por ubicación y evento para avisos de falta de comunicación y batería baja. El backend gestiona la cola y el envío mediante Gmail API, SMTP o Resend según su configuración. El inicio de sesión usa usuario y contraseña administrativos; el correo se usa como destinatario de avisos. La pantalla permite enviar una prueba sin crear una incidencia. La entrega real y la configuración del despliegue requieren verificación independiente. Consulta la [guía de usuario](guia-usuario-plataforma.md#alertas-por-correo) y la referencia local `CimaInvernadero/docs/ALERTAS_CORREO.md`.

### Roles y recorridos descritos

| Perfil | Recorrido/pantallas descritos | Límite |
|---|---|---|
| Alumnado/consulta | Inicio, plano, estado de nodos, lecturas e historial; guía prevista en CimaInvernadero/docs/manuales/alumnado-consulta.md. | No está en este checkout y no se revalidó una sesión web. No se afirma que todo esté visible en producción. |
| Encargado del invernadero | Ubicación, plano, zonas, ubicación/estado administrativo y avisos opcionales; guía prevista en encargado-invernadero.md. | Estado visual actual sin verificar; cambiar estado administrativo no apaga físicamente un nodo. |
| Administrador técnico | Registro de gateways/nodos/sensores, IDs, MAC, asignaciones, configuración y revisión de comunicación; véase el manual técnico y contrato API. | El formulario guarda el mapping solicitado; no demuestra cableado correcto ni configuración aplicada en gateway/nodo. |

Estos recorridos proceden de documentación del repositorio firmware y del contrato web. Al corte no hay capturas actuales de la aplicación web en este repositorio. Las imágenes de docs/Talleres son material histórico o propuestas, no capturas de producción.

### Estados y modelo de datos

El contrato separa estado administrativo de nodo (OPERATIVO, INACTIVO, EN MANTENIMIENTO), estado de comunicación/recencia (RECIBIENDO, ATRASADO, SIN_COMUNICACION) y presencia derivada. Un nodo operativo atrasado puede proyectarse como fallando. El estado administrativo de sensor es distinto de la salud de lectura; la salud por sensor todavía no llega/persiste por heartbeat según el contrato consultado. No deduzca ERROR, DESCONECTADO ni calibración a partir del estado administrativo. La cadencia de muestreo, la consulta de gestión y el margen de presencia son relojes distintos.

El modelo API publicado describe gateway, dispositivo/nodo, zona/ubicación, sensores/componentes, tipos de dato, configuración de medición, asignaciones gateway-nodo, instalación nodo-sensor, lecturas y órdenes. Los vínculos son explícitos; observar una MAC o trama no crea asignación.

Recorrido:

sensor → slot/canal del nodo → lectura ESP-NOW → validación/manifiesto y cola del C5 → POST autenticado → validación/deduplicación API → fila en base de datos → consulta desde aplicación web.

Una lectura distingue firmware_node_id, ID SQL de nodo/dispositivo, MAC de transporte, sensor_firmware_id/slot, canal físico, sensor_id SQL, tipo/unidad, boot_id y seq. boot_id/seq permiten correlacionar reintentos y deduplicar; no sustituyen hora civil. Sin reloj sincronizado, la API registra hora de recepción.

El contrato publicado describe GET /gateway/v1/manifest, POST /gateway/v1/heartbeat, POST /lecturas, rutas de comandos pending/lease/dispatch/ack y POST de candidatos. El C5 usa X-Gateway-Id y X-Gateway-Key; administración web usa bearer de usuario. No copiar secretos a informes.

### Qué confirma cada ACK

| Señal/respuesta | Confirma | No confirma |
|---|---|---|
| Callback ESP-NOW | Resultado de transmisión de capa MAC hacia el peer. | Que el receptor validó o aplicó el mensaje. |
| TELEMETRY_ACK / scope 1 del candidato | Trama aceptada en FIFO raw volátil del C5. | Persistencia central o supervivencia al reinicio. |
| MANIFEST_ACK | Nodo validó y guardó en NVS las revisiones identificadas en el ACK; el estado `APPLIED` se correlaciona con los hashes esperados. | Que el gateway confirmó su propia copia al servidor, una orden COMMAND_CONFIG, una lectura enviada o la activación de un actuador físico. |
| ACK de gestión RECEIVED | Nodo recibió/aceptó o rechazó la instrucción. | Que la muestra solicitada ya llegó al C5; esa lectura va en otra trama. |
| ACK de orden RECEIVED_NODE | Nodo reconoció el comando correlacionado. | Que lo persistió/aplicó. |
| ACK APPLIED | Nodo declara aplicada la revisión objetivo esperada. | Que el sensor midió bien o la web lo mostró. |
| HTTP 2xx / resultado por ítem | API atendió la solicitud; revisar accepted, duplicate o rejected. | Que cada lectura insertó fila nueva: rejected no inserta y duplicate ya existía. |
| ID de lectura consultado en Railway/BD | Registro persistido para esa lectura. | Exactitud de sensor/calibración ni presentación visual. |

### Confirmación del estado y manifiesto, extremo por extremo

Guardar un estado administrativo o una asignación en la web crea el **estado solicitado** en la plataforma. No equivale a que el C5 o el nodo ya hayan cambiado. El flujo de confirmación implementado en los checkouts locales tiene etapas distintas:

1. **Solicitado en la web:** guardar modo, intervalo o asignación actualiza el registro deseado en la BD. No confirma que el C5 o el nodo lo recibieron.
2. **`Sin confirmación del gateway`:** el C5 todavía no ha confirmado el manifiesto vigente. HTTP 200 de `GET /api/gateway/v1/manifest` solo confirma la respuesta del servidor. El C5 valida el documento, guarda la copia en NVS, la activa localmente y luego envía `POST /api/gateway/v1/manifest/ack` con `manifest_revision` y `assignment_revision`. Un HTTP 200 con `gateway_received: true` confirma ese par; 409 significa que la revisión quedó obsoleta y debe descargarse de nuevo.
3. **`Gateway recibió la configuración vigente`:** el servidor aceptó el acuse después de guardar/activar la copia C5. No significa que el nodo haya recibido la nueva revisión. `Gateway tiene una configuración anterior` indica que el acuse registrado no coincide con el manifiesto deseado.
4. **`El nodo aún no reporta sus revisiones` / `El nodo reporta revisiones anteriores` / `El nodo reporta las revisiones actuales`:** el nodo recibe `MANIFEST_CONFIG` por ESP-NOW, valida y guarda en NVS; luego devuelve `MANIFEST_ACK`. En el siguiente heartbeat reporta `manifest_revision_applied` y `assignment_revision_applied`. La web calcula si ambos hashes están ausentes, difieren o coinciden con los deseados. Coincidencia confirma revisiones reportadas, no una lectura nueva ni exactitud/calibración.

La pantalla Gateway muestra `Estado del nodo` y, aparte, el acuse del gateway y el resultado de hashes del nodo. En el checkout revisado, `Estado del nodo` procede del campo web `dispositivo.estado`; la consulta de asignaciones no devuelve `effective_mode` de presencia y el componente no lo muestra. Por tanto, no lo describas como el último modo físicamente confirmado. Mientras esté pendiente, la instrucción de producto debe conservar el último modo confirmado y mostrar el nuevo modo solicitado aparte; esa presentación no queda demostrada por el código de esta vista. La falta de confirmación tampoco demuestra rollback ni aplicación.

El manifiesto actual describe nodos, estados, intervalos y asignaciones de sensores. No incluye una salida/actuador físico ni confirma que una bomba, válvula o relé haya actuado. La existencia de reglas/tareas de actuador en la web no prueba un vínculo ni accionamiento eléctrico.

**Nivel de evidencia:** API/backend, frontend, C5 y nodo tienen código local para el flujo. La web de Monitorin mostró el 13-dic los textos “Gateway recibió la configuración vigente” y “El nodo reporta las revisiones actuales”; el panel local del C5 no mostró un reporte del Nodo 4 en ese arranque. Esa vista no demuestra un heartbeat reciente posterior al cambio ni una cadena física estable. No se verificó el despliegue/migración de la revisión actual en Railway ni un HTTP 200 de acuse recibido físicamente del C5.

### Verificaciones locales y observación web/panel al 13-dic-2026

| Parte | Resultado reportado | Límite de evidencia |
|---|---|---|
| API/frontend/build, 12-dic | 22 pruebas API aprobadas, 1 integración omitida por BD temporal; 16 suites/71 pruebas frontend aprobadas; build web y build C5 exitosos en carpetas aisladas. | Resultados locales reportados; no despliegue ni placas. |
| Simulación backend/UI, 13-dic | 11/11 pruebas backend de ACK/hash; 1/1 integración API+MySQL en BD temporal; pruebas UI Gateway 16/16; host manifest/mode/command tests PASS según el informe fechado. | Simulan contrato; no ejecutan Railway, radio, NVS físico ni nodos. Son corridas distintas del recuento frontend 16 suites/71 de 12-dic. |
| Panel local C5, 13-dic | Recibió en ese arranque telemetría de A0=0.00 % y A3=61.83 %; A1 fue lectura inválida (3247.25 mV diagnóstico), A2 se mostró desconectado (9.38 mV), batería 454 mV sin %. | No es calibración; el texto “desconectado” es clasificación del firmware/panel, no inspección eléctrica. |
| Página Monitorin, 13-dic 05:25 | Tras guardar nodo OPERATIVO, mostró “Gateway recibió la configuración vigente” y “El nodo reporta las revisiones actuales”. | El panel C5 mostró 0 reportes en ese arranque y no registró heartbeat/lectura nuevos después del cambio; hashes visibles no cierran telemetría física reciente ni prueban el modo real post-cambio. |
| Deep sleep/consumo | No se reinició ni probó sueño en el Nodo 4 durante esta revisión. | La configuración de perfil no demuestra flasheo, autonomía ni consumo real. |
| Despliegue y flasheo | No se desplegó/flasheó C5 o nodos en esta limpieza. | La integración completa web→API→C5→ESP-NOW→nodo→C5→API queda pendiente. |

### Diferencia de contrato que requiere conciliación

El contrato actual diferencia manifiesto (estados, intervalos y asignaciones) de `COMMAND_CONFIG` (otra configuración versionada). No mezcles sus ACKs: `MANIFEST_ACK` confirma hashes del manifiesto, no la revisión de un comando. La disponibilidad/edición del intervalo en la pantalla desplegada debe verificarse aparte; el rango admitido por código/contrato no prueba que el control esté desplegado ni que se haya aplicado en placa.

El informe del 11-dic acredita lecturas de A0 persistidas en Railway. Prueba esa ruta concreta y esa corrida; no demuestra que el nuevo ciclo de acuse de manifiesto esté compilado, activo o desplegado. Registra URL/entorno, commit/configuración y resultado por ítem al verificarlo; 30 s es el intervalo físicamente observado en la corrida histórica.

La revisión local de CimaInvernadero del 12-dic muestra que el formulario envía `sensor_id`, `sensor_firmware_id` y `canal`, y el contrato conserva esos tres campos. Esto elimina la omisión de canal que aparecía en documentación anterior; no verifica que el canal escrito coincida con el cableado ni que el nuevo flujo de manifiesto se haya probado en placa. El resultado 11-dic confirma A0 en API, no resuelve todos los canales.

## 2. Firmware del gateway C5 y nodos ESP32

### Arquitectura y comunicación

Los proyectos activos documentados son firmware/nodo/ y firmware/gateway/, con lógica compartida en firmware/comun/ y el formato bytewise de radio en firmware/protocol/v3/. “v3” nombra el formato interno de trama, no una versión de producto. Los árboles de Pruebas/ son prototipos separados; no asumir que participan en el CMake activo.

El nodo arranca, recupera identidad/configuración, abre una ventana de gestión y, en modo operativo, mide cuando corresponde. Prepara una trama de hasta 250 bytes, transmite, espera ACK de aplicación correlacionado por boot_id/seq, reintenta el mismo frame dentro de límite/backoff y decide dormir según la respuesta/configuración. El gateway valida trama/vínculo, administra manifiesto/candidatos, encola telemetría, traduce slot/canal a IDs SQL y hace HTTP desde tareas separadas. Código de protocolo no equivale a validación del adaptador ESP-IDF ni a despliegue.

ESP-NOW necesita MAC/canal compatibles. Wi-Fi del C5 ofrece AP local y, con configuración y credenciales, acceso al router/API. El gateway no puede despertar por radio a un nodo dormido. La ruta ESP-NOW está apagada por defecto en la configuración de referencia revisada; comprobar ambos sdkconfig antes de compilar.

### IDs, manifiesto, comandos y colas

- El manifiesto autoriza firmware ID/MAC, sensores/slots, estados y revisiones. El gateway conserva la última copia válida; un manifiesto ambiguo no debe aplicarse parcialmente.
- CAPABILITIES de MAC no vinculada informa un candidato observado; no enrola ni autoriza lecturas productivas u órdenes.
- El firmware también tiene un flujo de comandos `pending → lease → dispatch → ACK RECEIVED_NODE/APPLIED/REJECTED`, separado de las revisiones de manifiesto. No confundas esos ACK con la confirmación del estado/intervalo/asignación ni los presentes como prueba de accionamiento físico. Ninguno se verificó en placa en esta revisión.
- El estado candidato y el sondeo del 11-dic describen/observan una cola RAM de 64 tramas (0/64, cero descartes durante esa ventana). El contrato publicado también conserva una nota de implementación anterior que menciona ocho tramas. No generalices capacidad entre builds; el ACK scope 1 solo confirma aceptación local volátil.
- El estado candidato describe cola de comandos y manifiesto válido persistidos en NVS. Diagnósticos, promedio/RSSI/caché y lecturas locales de mantenimiento son temporales; revisar el detalle antes de operación.
- Reintentos conservan boot, secuencia y mapping. Inspeccionar resultado por lectura antes de retirar un elemento pendiente.

### Modos y sueño

| Modo | Muestreo productivo | Gestión | Evidencia |
|---|---|---|---|
| OPERATIVO | Permitido cuando toca y la configuración lo solicita. | Rendezvous y presencia. | Nodo 4 a 30 s en prueba despierta; no prueba la política final. |
| EN MANTENIMIENTO | Omite envío productivo; puede reunir diagnóstico local bajo reglas de gateway/manifiesto. | Mantiene oportunidad de gestión. | Código/política host documentados; falta cambio físico/visual. |
| INACTIVO | Sin muestreo productivo; puede reportar estado/batería y consultar gestión. | No significa apagado ni fuente desconectada. | Falta prueba física de modo y retorno. |

La cadencia inicial de respaldo es **30 s**, no 600 s. Kconfig la usa solo cuando NVS no contiene un intervalo válido. Cuando el nodo recibe una cadencia válida del gateway la persiste en NVS asociada al `firmware_node_id` y la conserva si pierde comunicación; editar Kconfig no cambia una cadencia ya guardada en NVS ni en el sdkconfig de un build. Los intervalos 600/1200/2400/3600 s son escalones de la política de batería del gateway bajo sus condiciones de aplicación, no el arranque por defecto. Si el manifiesto trae el intervalo explícito de prueba menor a 600 s, el gateway lo conserva como tal. La consulta de gestión es un reloj aparte.

Deep sleep es otra opción de configuración, no una consecuencia automática de cadencia o porcentaje. Al dormir se pierde radio y se reinicia la aplicación en el despertar; hace falta prueba de consumo/autonomía en placa antes de afirmar ahorro.

| Configuración local observada al 14-dic | Deep sleep | Jitter de reintento | Cadencia de respaldo | Alcance |
|---|---|---:|---:|---|
| `firmware/nodo/sdkconfig.install-node1`, `sdkconfig.install-node2`, `sdkconfig.install-node3` | `y` en los tres | 0 s en los tres | 30 s | Configs actuales guardadas para perfiles C3; no prueban qué binario está instalado en cada placa. |
| `firmware/nodo/sdkconfig.node4` | Perfil de prueba despierta | No tratar como perfil de instalación | 30 s | Snapshot de prueba del Nodo 4. |
| `firmware/nodo/config/nodo4-wroom-sen0193.defaults` | `y` | 0 s | 30 s | Preset candidato de instalación; aún no demuestra build/flasheo. |
| `firmware/nodo/config/nodo4-wroom-sen0193-test.defaults` | Mantener despierto | No aplicar a instalación | 30 s | Perfil de prueba. |

Los `sdkconfig*.old` ya se movieron fuera de la carpeta activa a [firmware/nodo/backups/sdkconfig-antiguos-2026-12-14](../../firmware/nodo/backups/sdkconfig-antiguos-2026-12-14/README.md); sus hashes están en ese índice. También hay snapshots previos bajo `firmware/nodo/config/backups/`; no confundirlos con los archivos actuales de arriba. El [catálogo de builds](../../firmware/BUILD_CATALOG.md) advierte qué artefactos son históricos; no usar solo el nombre de una carpeta como prueba de vigencia.

### Evidencia de integración del 11-dic

En la ventana 22:10:24–22:15:30 (America/Tijuana), se observaron 11 sondeos del C5, secuencias 102–112 y luego 125 en una verificación posterior, RSSI aproximado −54 a −51 dBm. Railway registró IDs 5641–5651 para SEN0193 A0 en %. A0 subió de 0 a cerca de 4.29 % aunque la sonda fue descrita seca. El informe indica que A1 no tenía sonda instalada y el panel la mostraba Desconectado; A2/A3 aparecían inválidos; batería 454 mV sin porcentaje. La vista web oficial no se verificó porque venció la sesión del dashboard. Véase [resultado del 11-dic](../../Pruebas/Resultados/Nodo4_C5_API_2026-12-11.md).

La recepción de anuncios de candidato del 7-dic y la prueba ADS/SEN0193 del mismo día fueron ensayos separados con imágenes distintas. No combinar sus resultados con el 11-dic.

## 3. Pruebas del Nodo 4 (ESP32-WROOM DevKit + ADS1115 + SEN0193 + C5)

La secuencia agrupa los informes y pantallas de distintas fechas, además de observaciones que el usuario relató el 12-dic. No representa un único montaje continuo: cambian imagen, configuración, red y cableado. Se distingue informe/log, medición indicada por el usuario, estado del panel local y dato persistido por API/web.

| Fecha/ensayo | Objetivo | Montaje/firmware | Observación y tipo de evidencia | Qué valida | Qué no valida |
|---|---|---|---|---|---|
| 07-dic, ADS/SEN0193 | Leer entradas y comprobar conversión local. | WROOM DevKit V1; ADS1115 0x48; SDA32/SCL33; A0–A3; desecha primer MUX y resume cinco muestras; radio activa, despierto, 30 s. ESP-IDF 5.5.2; DHT22/VEML7700 apagados. | Informe de banco y consola COM4: A0≈2718 mV, A1≈0.5 mV, A2≈599 mV, A3≈2714.6–2714.8 mV. Referencias distintas por canal en esa imagen. | Build ESP-IDF reportado PASS; aplicación flasheada a 0x10000 conservando NVS; ADC leyó canales; A3 fue preparado como ≈0.19 %; ciclos 2–4 obtuvieron ACK de recepción local del C5. | El ACK solo cubre cola RAM; no API. No demuestra cableado final, calibración útil, presencia eléctrica ni batería válida. |
| 07-dic, radio | Observar recepción de anuncios. | Otra imagen Nodo 4 despierta, aviso cada 30 s; C5 separado, COM4/placa C5. | Log de consola/página local: C5 vio ID técnico 4 como candidato no vinculado; registro inválido/vacío y router desconectado. | Recepción física ESP-NOW de anuncios en esa corrida. | No es vínculo, ACK de aplicación, lectura, manifest aplicado, orden ni telemetría. No combinar con el ensayo ADS del mismo día. |
| 08-dic, integración | Revisar vínculo/manifest y conectividad central del C5. | Estado de red distinto; C5 sin asociación al hotspot; informe de integración independiente. | GET de manifest autenticado respondió HTTP 200 y describió vínculo SQL↔firmware↔MAC. La página local mostró STA desconectada, registro inválido/cero nodos; tras guardar red contestó 202 y reinició, pero siguió sin conectarse. | El endpoint respondió y el registro central tenía una asignación en ese momento; el C5 aceptó guardar parámetros de red. | La presencia central CURRENT no prueba copia/aplicación local; no se confirmó una lectura nueva, comandos ni ACK APPLIED. |
| 11-dic, integración continua | Probar Nodo 4→C5→Railway para SEN0193 A0. | Nodo COM4 y C5 COM16; imagen despierta, deep sleep desactivado; cadencia pedida 30 s, observada 30–31 s. | Informe con sondeos/log y consulta API: ventana 5 min 6 s, seq 102–112; IDs de lectura 5641–5651 para sensor SQL 5/A0 en %, cola 0/64, radio_rx_dropped=0, telemetry_evicted=0. Luego seq 125 e ID 5664. RSSI reportada −54 a −51 dBm. | A0 llegó por radio y una lectura porcentual quedó persistida en Railway repetidamente durante esa ventana. | No prueba exactitud de humedad, ACK de aplicación capturado, otros canales, batería, órdenes, modos, sueño, cola offline ni dashboard visual. |
| 12-dic, revisión de cableado relatada por el usuario | Investigar diferencias entre entradas/sondas observadas. | No hay hoja de corrida consolidada. El usuario relató sondas con cables negro/azul/verde/amarillo, VCC/GND compartidos y movimiento de solo OUT entre A0–A3; 47 kΩ reportado solo en A1 durante esa disposición. También mencionó otro ADS sin alimentación/MCU con GND compartido. | Lecturas de distintas pantallas/ciclos: ~599–610 mV y cálculos 83–88 % en algunos slots, ~0.5 mV en otro y luego ~4.0 V con estado inválido. Medición de multímetro relatada: 2.67 V en A0 y 1.21 V en A2 con sondas secas; después, SEN0193 verde solo en A2 y salida cercana a 4.83 V. No quedó mapa color→canal/placa reproducible. | Aporta indicios de variación entre cableado/ciclos y una condición que requiere revisar nivel eléctrico. | No es caracterización controlada ni confirma correspondencia de color, slot, sensor, pull-down, placa o mV publicados por UART/API. No autoriza a clasificar una entrada como desconectada. |
| 13-dic, telemetría y confirmación de manifiesto | Contrastar el panel local del C5 y Monitorin durante cambios de modo/configuración. | Informe separado [`Nodo4_modos_y_confirmaciones_2026-12-13.md`](../../Pruebas/Resultados/Nodo4_modos_y_confirmaciones_2026-12-13.md). C5 en canal 11; no se flasheó ni puso Nodo 4 en deep sleep. | Panel C5: A0 0.00 % y A3 61.83 %; A1 3247.25 mV diagnóstico/lectura inválida; A2 9.38 mV/desconectado según clasificación de firmware; batería 454 mV sin %. Monitorin mostró a las 05:25:59 `Gateway recibió la configuración vigente` y `El nodo reporta las revisiones actuales` tras volver a guardar el nodo OPERATIVO. En la observación local posterior se indicó 0 reportes desde ese arranque; valores web A0/A3 eran anteriores al cambio. | Recepción local de A0/A3 en la ventana del panel, presencia en la web de acuse gateway y hashes actuales reportados. Las pruebas host y API/MySQL del informe cubren lógica, no placas. | No prueba un heartbeat nuevo posterior al cambio ni cadena continua C5↔nodo↔API. La pantalla muestra revisiones vigentes, no confirma por sí sola el modo físico más reciente. A1/A2 no son validación eléctrica; valores no calibran sondas. |

### Detalle del primer ensayo de banco (7-dic)

En esa imagen, A0 usó referencias seca/mojada 2596/925 mV y se omitió porque superó el extremo seco; A1 y A2 no tenían calibración y quedaron como diagnóstico; A3 usó 2718/977 mV y produjo aproximadamente 0.19 % estimado. La lectura de batería fue cerca de 454 mV reconstruidos, fuera del rango de porcentaje. No significa 0 %. Los mV que aparecen en consola no son los mismos datos que el gateway publica como humedad. El informe fuente es [Nodo4_SEN0193_2026-12-07.md](../../Pruebas/Resultados/Nodo4_SEN0193_2026-12-07.md).

### Detalle de la integración API (11-dic)

El A0 descrito como seco subió desde 0 hasta ~4.29 % en la ventana y más tarde alcanzó 6.15649 %. Ese valor porcentual fue el que se insertó en API; los milivoltios observados localmente no se enviaron como humedad. Persistencia está comprobada para ese sensor/canal y esa corrida, pero la escala y calibración no: no se debe usar el porcentaje para riego.

En esa corrida solo A0 tenía sonda productiva: A1 no tenía sonda instalada según el informe y el panel lo mostraba Desconectado; A2/A3 aparecían inválidos. Las cuatro ranuras del manifiesto figuraban operativas, por lo que el nodo podía aparecer con fallas aunque A0 llegara a API. La batería permaneció aproximadamente en 454 mV y sin porcentaje. No se cambiaron estados ni inventario. El informe fuente es [Nodo4_C5_API_2026-12-11.md](../../Pruebas/Resultados/Nodo4_C5_API_2026-12-11.md).

### Configuración universal provisional del 12-dic y estado del build

La decisión registrada fue copiar por defecto a A0–A3 la referencia usada en A0 (2596 mV seca / 925 mV mojada), habilitar por configuración la validación pull-down para las cuatro entradas y conservar ajustes independientes en menuconfig. Los presets actuales de Nodo 4 contienen esos valores y opciones, y la política documenta que son provisionales. Esta igualdad de configuración no demuestra sondas eléctricamente equivalentes ni calibra el sustrato.

Se revisó el build-codex-node4-dry-margin que existe en el repositorio: su sdkconfig.json generado conserva la configuración anterior (A1/A2/A3 sin referencias, A2/A3 sin validación de presencia y deep sleep desactivado), y el directorio no contiene un binario de aplicación de Nodo 4 identificable. La configuración universal aparece en los presets fuente con fecha de archivo del 12-dic, pero no se encontró log/hash de un build de aplicación posterior ni comprobante de flasheo que la vincule a la placa. Estado documental: **configuración fuente preparada; compilación/flasheo del perfil universal no comprobados**. El backup previo está en backups/sen0193-universal-config-before-20261212-01.

### Cuidado eléctrico sobre la salida reportada de 4.83 V

El usuario informó cerca de 4.83 V en la salida de una sonda asignada a A2, pero la conexión y referencia de esa lectura no quedaron documentadas. No asumir que es el voltaje seguro del pin ADS. Antes de conectar esa salida a una entrada analógica, identificar el sensor, medir AOUT respecto a GND común y medir VDD real del ADS1115. Si se confirma que AOUT está por encima de los rieles del ADS, detener la conexión y revisar alimentación/acondicionamiento; no intentar resolverlo cambiando de canal. No continuar con ese cable conectado hasta reconciliar las tensiones.

### Conclusión defendible

- Sí hubo envío de humedad estimada en porcentaje desde SEN0193 A0 del Nodo 4, por ESP-NOW al C5 y después a Railway; la API persistió 11 lecturas consecutivas en la ventana del 11-dic. En esa ventana la cola observada fue 0/64 y no reportó descartes.
- El porcentaje no es metrológicamente confiable: la lectura descrita seca siguió aumentando. A1–A3 no quedaron validados productivamente en esa corrida; batería, sleep/wake, control físico de modos/órdenes, offline/reinicio, Nodo 1–3 y dashboard oficial siguen pendientes.
- Las observaciones relatadas el 12-dic son pistas de diagnóstico con estados de cableado distintos, no un ensayo controlado ni sustituto de los informes con log.

### Siguiente prueba mínima, sin volver a mover OUT entre canales

No repetir la integración API del 11-dic ni intercambiar cables entre A0–A3. Para aislar la incertidumbre eléctrica, preparar una sola SEN0193 identificada, un único canal ADS fijo y el cableado final documentado. Preferir A2 solo si se confirma que ahí está la sonda verde; marcar físicamente sensor, OUT, AIN, VCC y GND. Registrar qué placa ADS está alimentada y retirar del ensayo cualquier módulo sin alimentación para que no altere la referencia común.

1. Con alimentación desconectada, fotografiar/registrar continuidad de VCC, GND y OUT; medir el valor real del pull-down instalado y anotar exactamente entre qué AIN y GND está. No inferir el canal por color.
2. Energizar sensor y ADS con su configuración final. Antes de unir OUT a AIN, medir con multímetro VCC y AOUT respecto al mismo GND y anotar VDD del ADS. Si AOUT vuelve a medir ~4.83 V o supera los rieles de entrada del ADS, detenerse y revisar la interfaz de tensión antes de conectarlo.
3. Solo si el nivel es compatible, conectar OUT a ese AIN fijo. Mantener la sonda seca, registrar en una misma línea temporal la mediana/mV del UART para ese canal, hint/validez y lectura porcentual. No cambiar calibración universal ni inferirla de esta única condición.
4. Si hace falta validar presencia, desconectar físicamente la sonda manteniendo el mismo canal y pull-down; guardar por separado la lectura UART vacía y la medición con multímetro. Llamar “desconectada” solo si la desconexión es física y la separación eléctrica se repite con criterio acordado.
5. Adjuntar una sola hoja de corrida con foto/croquis del arnés, valores de multímetro, recorte UART con fecha, Kconfig/preset exacto y resultado. No es necesario volver a probar C5/API para responder esta pregunta eléctrica.

## 4. Cableado, electrónica y pinout por perfil

Los siguientes son valores de configuración/perfil leídos en manuales, Kconfig y firmware. El pinout “validado” en software no certifica continuidad/soldadura de una unidad. Véanse guías de [Nodo 1/3](nodo1-y-3-c3.md), [Nodo 2](nodo2-c3.md), [Nodo 4](nodo4-wroom.md), [gateway](gateway-c5.md) e [inventario](inventario-hardware.md).

| Perfil/placa | Señal | Referencia | Evidencia |
|---|---|---|---|
| Nodo 1/3 ESP32-C3 SuperMini | DHT22 DATA | GPIO4 | Default de software; unidad/arnés por inspeccionar. |
| Nodo 2 ESP32-C3 | DHT22 DATA | GPIO4 | Default configurable; no hay prueba física completa. |
| Nodo 2 ESP32-C3 | VEML7700 I²C | SDA GPIO5, SCL GPIO6, dirección 0x10 | Perfil software, no corrida física completa. Lux no es PAR/PPFD. |
| Nodo C3 | Divisor de batería | GPIO0 / ADC1_CH0 | Configurable; ensayo físico de WROOM no valida C3. |
| Nodo 4 ESP32-WROOM DevKit V1 | ADS1115 I²C | SDA32/SCL33, dirección 0x48 | Usado en pruebas físicas del 7 y 11-dic. |
| Nodo 4 ESP32-WROOM | SEN0193 analógico | ADS1115 A0–A3; slots 0x10–0x13 | A0 llegó a API el 11-dic; otros canales no aprobados. Pull-down previstos; en la revisión de cableado relatada el 12-dic, se informó uno solo en A1. No hay mapa final de resistores. |
| Nodo 4 ESP32-WROOM | Divisor batería | GPIO34 / ADC1_CH6 | En prueba: 454 mV reconstruidos y porcentaje inválido; comparar con multímetro. |
| Gateway Waveshare C5 N16R8 | LED2 WS2812B | GPIO27 | Pin de esquema/firmware; evitar añadir carga/resistencia sin revisar strapping. |

| Elemento | Conexión de referencia | Precaución/evidencia |
|---|---|---|
| DHT22 | VCC, GND común y DATA GPIO4 por defecto. | Confirmar variante, pull-up y tensión del módulo. Mantener señal compatible con lógica 3.3 V. Driver presente no prueba cableado. |
| VEML7700 | SDA/SCL C3 (5/6), dirección 0x10. | Confirmar regulador/pull-ups del breakout. No poner pull-ups I²C a 5 V sobre GPIO ESP32. |
| ADS1115 | I²C WROOM SDA32/SCL33, ADDR 0x48 en ensayo; VDD/GND/AIN. | Confirmar módulo, ganancia y pull-ups. Entrada debe respetar límites absolutos y rieles; full-scale no protege de sobretensión. |
| SEN0193 | VCC/GND del sensor; AOUT a ADS1115 A0–A3. | No conectar AOUT directamente a GPIO MCU en este perfil. Confirmar tensión máxima frente a VDD ADS. Calibrar cada sonda/sustrato; % no es humedad volumétrica. |
| Presencia SEN0193 | Diseño: 47 kΩ de cada AIN a GND común. | La observación del 12-dic reportó un resistor solo en A1 durante una disposición de prueba; no confirma juego final A0–A3. Kconfig no prueba presencia física. |
| Divisor de batería | R1 220 kΩ de positivo de celda antes del regulador al punto medio; R2 100 kΩ del punto medio a GND; punto medio al ADC1. | Valores de referencia, medir resistencias/voltajes. No llevar batería/5 V directo a GPIO. Química de celda sin confirmar. |
| Alimentación | Referencia: celda, switch SPST, TPS63020 buck-boost, salida 3.3 V, capacitores 10 µF. | Esquema/composición no confirma pieza montada. Confirmar química, polaridad, carga/protección y tierra. |
| Filtro ADC | Nota recomienda capacitor cerámico de 0.1 µF del punto medio a GND cerca del ADC. | No hay evidencia de instalación; es recomendación, no conexión validada. |
| Tierra | GND común de MCU/ADC/sensores alimentados desde el mismo nodo. | Verificar continuidad antes de encender. No deducir GND por color; el manual advierte que el blanco puede llevar GND en un tramo. |

**Niveles eléctricos:** no aplicar 5 V a GPIO ESP32. Verificar reguladores y pull-ups de cada breakout. Mantener entradas ADS dentro de límites del chip/placa. Desenergizar antes de cambiar cables. El CAT5 reportado se usa como mazo de señal; no hay pinout T568A/B confirmado ni prueba de cubierta, sellado, alivio de tensión, humedad o UV.

### Medidas de banco registradas

| Fecha/corrida | Medida | Resultado | Interpretación |
|---|---|---|---|
| 07-dic, Nodo 4 ADS | A0 ≈2718 mV; referencias 2596/925 | Superó extremo seco y se omitió como porcentaje en esa imagen. | No certifica calibración ni pull-down instalado. |
| 07-dic | A1 ≈0.5 mV; A2 ≈599 mV | Sin calibración, diagnóstico local. | No distingue por sí solo conectado/desconectado. |
| 07-dic | A3 ≈2714.6–2714.8 mV; refs 2718/977 | ≈0.19 % estimado, única lectura preparada para radio. | Corrida distinta al resultado API 11-dic. |
| 07-dic | Batería | ≈454 mV reconstruidos, porcentaje inválido. | No significa 0 %; medir con multímetro. |
| 11-dic, API | A0 | 0→≈4.29 % con sonda descrita seca. | Persistencia API probada; exactitud/calibración cuestionadas. |

## 5. Impresión 3D y montaje

La auditoría encontró proyectos Proteus (.pdsprj), circuito SPICE (.cir), diagramas de referencia y fotos históricas. **No encontró archivos STL/3MF/STEP/SCAD, planos acotados, perfil de laminado, orientación/soportes ni registro de material.** No hay base para dar dimensiones, tolerancias o instrucciones de impresión.

Los soportes/cajas de diagramas son propuestas, no piezas fabricadas verificadas. Para cerrar la sección, agregar CAD versionado; cotas de placa, conectores, batería, switch y salidas de sonda; holgura/tolerancia medida; fotos con regla/calibrador; y, solo si hay registro, material, impresora, boquilla/capa, orientación, soportes y resultado de ajuste. No afirmar impermeabilidad o resistencia exterior por tener una caja impresa.

## 6. Instalación, operación y diagnóstico

Antes de energizar: etiquetar modelo/revisión, nodo, firmware ID, MAC, gateway y sensores; comparar cableado con perfil; revisar polaridad, continuidad, tierra, cortos, batería y nivel de señales; comparar batería/punto medio con multímetro; verificar configuración de radio/canal/identidad/manifiesto; mantener secretos fuera de Git. No instalar cable sin clasificación ambiental en zonas húmedas.

En operación, el C5 debe permanecer activo para recibir nodos. Su página local es diagnóstico, no la web central. Un nodo dormido puede no responder de inmediato a cambios. Revisar por separado modo, presencia, última lectura, sensor, hora de recepción, señal y batería. Apagar antes de cambiar cableado.

| Síntoma | Comprobación ordenada | No concluir |
|---|---|---|
| Nodo ausente | Alimentación/arranque → ID/boot → radio en ambos → canal/MAC → panel local → manifest/asignación. | Que el sensor falló. |
| Candidato sin vínculo | Comparar firmware ID/MAC con ficha central; crear vínculo explícito; confirmar manifest/revisión. | Que candidato está autorizado. |
| Gateway ve trama, web no | ACK scope/cola → mapping slot/canal → Wi-Fi/API → resultado por ítem → ID persistido. | Que callback MAC/LED verde es inserción. |
| API tiene lectura, tablero no | Confirmar sensor/tipo/ubicación/rango de consulta y sesión/versión web. | Que API falló sin revisar registro. |
| SEN0193 inválido | Revisar mV, AOUT, GND, canal/slot, entrada vacía/sonda, 47 kΩ instalado y calibración. | Que Kconfig confirma resistor o desconexión. |
| Batería 454 mV / % nulo | Medir celda, divisor, punto medio y ADC; revisar escala. | Que está agotada. |
| Modo no cambia | Pending → lease → dispatch → transmisión → ACK → revisión aplicada → heartbeat. | Que HTTP 200 aplicó orden. |
| C5 reiniciado sin red | Revisar NVS/manifest y cola RAM; reconectar y verificar API. | Que telemetría pendiente RAM sobrevivió reinicio. |

## 7. Matriz reproducible de pruebas

Registrar hora/zona, placa/revisión, sensores/canal, commit, IDF, target, sdkconfig sanitizado, hash, puerto, estado NVS, instrumento, condiciones, pasos y evidencia. PASS aplica solo a esa combinación.

| ID | Procedimiento | Aceptación/evidencia | Estado al corte |
|---|---|---|---|
| T01 Perfil/build | Build separado C3, WROOM, C5; registrar Kconfig. | Log/hash por perfil, opciones corresponden a cableado. | Véase [catálogo](../../firmware/BUILD_CATALOG.md); builds históricos/candidatos no identifican necesariamente la imagen de unidad actual. |
| T02 Sensores | Leer DHT/VEML/ADS individualmente y variar condición conocida. | Unidad, canal, error/ausencia; un fallo no bloquea otros. | ADS/SEN0193 parcial 07-dic y A0/API 11-dic; DHT/VEML no acreditados en esas imágenes. |
| T03 Identidad/manifest | Registrar ID/MAC, enlazar explícitamente, reiniciar y comparar revisiones. | Candidato no vincula; manifest válido/revisión coherente tras alta. | Candidato no vinculado 07-dic. El informe 13-dic registra etiquetas de acuse gateway y hashes actuales en la página, pero el C5 indicó cero reportes en ese arranque; no se asume heartbeat físico nuevo posterior al cambio. |
| T04 Telemetría E2E | Enviar muestra; inspeccionar cada resultado, BD/API y web autenticada. | accepted con ID central; duplicado controlado; captura de pantalla. | A0 persistida en Railway y 11 ciclos seguidos el 11-dic. El panel local mostró A0/A3 el 13-dic, pero el C5 indicó cero reportes en el arranque posterior; no demuestra una cadena continua ni actualización fresca del tablero. |
| T05 ACK | Comparar callback MAC, ACK scope, boot/seq y cola; después revisar POST. | ACK correlacionado y resultado central independiente. | Secuencia/API observadas; ACK aplicación no capturado en UART. |
| T06 Órdenes/modos | Pending→lease→dispatch→radio→RECEIVED_NODE→APPLIED/rechazo→heartbeat; probar tres modos y retorno. | ID/revisión/modo aplicado coincide. | La web mostró acuse gateway y hashes actuales el 13-dic. Falta evidencia local de heartbeat reciente tras el cambio y verificación de los tres modos, especialmente INACTIVO, en placa. |
| T07 Reintento/offline | Caer API durante lecturas, recuperar, repetir seq y reiniciar C5. | Medir descartes/duplicados y límite RAM/NVS. | Lógica host citada; recovery físico pendiente. |
| T08 Batería | Comparar celda/ADC/divisor con multímetro a varios niveles. | Error dentro de tolerancia acordada previamente; cadencia registrada. | 454 mV y porcentaje inválido; comparación pendiente. |
| T09 Sueño | Habilitar deep sleep, medir wake, radio y próxima lectura/consumo. | Ventana y secuencia coherentes, consumo registrado. | Imagen Nodo 4 del 11-dic despierta. Hay perfiles de configuración con sueño activo para C3 y un preset candidato Node4, pero no acreditan build, flasheo ni autonomía; `sdkconfig.node4` es perfil de prueba despierta. |
| T10 Canales SEN0193 | Medir vacío/seco/mojado con 47 kΩ físico instalado por canal. | Separación repetible y calibración individual; inválidos no producen %. | No hay mapa final del pull-down: el usuario reportó uno solo en A1 durante una disposición de prueba; A2 no resuelto. |
| T11 Wi-Fi/offline | Retirar/recuperar router; observar AP, reintentos, NVS y POST posterior. | Recuperación documentada sin reset manual; registrar pérdidas. | C5 sin asociación en prueba 07-dic; E2E recuperación pendiente. |
| T12 Armado/3D | Inspeccionar caja y cable; medir cotas y si hay CAD documentar material/parámetros. | Fotos actuales y medidas; criterio ambiental explícito. | Sin archivos CAD 3D ni fotos actuales identificables. |

Los ensayos host se listan en firmware/STATUS_CANDIDATO.md y resultados. No se ejecutaron nuevas pruebas al preparar este manual.

## 8. Evidencia visual disponible

![Vista histórica del invernadero, Taller 1. No muestra la instalación actual ni permite identificar placas, sensores o zonas vigentes.](../Talleres/Taller_1/imgs/Foto_1_Invernadero.jpeg)

Hay diagramas de arquitectura/comunicación, pinouts SVG y composición de alimentación en docs/manuales/imagenes/, además de imágenes históricas en docs/Talleres/Taller_1, Taller_2, Taller_4, Taller_5, Taller_7 y Taller_8. El [inventario](inventario-hardware.md) incluye otras fotos históricas con pies que limitan su alcance. No hay capturas recientes del dashboard ni fotografías actuales legibles de placas/cajas/sensores. Los informes de resultados dan evidencia textual/log; los diagramas no sustituyen mediciones.

## 9. Pendientes y riesgos de evaluación

1. Verificar en web y placa qué cadencia está aplicada, resolver diferencia observada entre el intervalo web y la cadencia C5/NVS, y cotejar el rango entre firmware, backend y despliegue. La configuración Kconfig de 30 s solo es respaldo si NVS no tiene valor válido.
2. Seguir sensor_id/slot/canal desde UI hasta BD, manifiesto, trama y POST; validar el canal contra cableado final y probar más de un canal. La UI local incluye los campos, pero el cableado y el flujo físico siguen pendientes.
3. Recalibrar A0; investigar deriva en seco de 0→4.29 %; instalar y verificar pull-down A0–A3. No usar % para riego.
4. Medir divisor/batería con multímetro, identificar química real, validar cadencia/consumo.
5. Completar órdenes/ACK en placa y probar los tres modos, retorno y pérdida de radio; capturar heartbeat fresco posterior a la aplicación. El estado solicitado mostrado por la UI no es evidencia del modo efectivo.
6. Probar sleep/wake, pérdida/reconexión Wi-Fi y reinicio C5 para confirmar RAM/NVS.
7. Validar nodos 1/2/3 y DHT22/VEML7700 en placas, builds y cableado reales.
8. Revalidar dashboard autenticado y registrar versión, nodos, lecturas/historial y estados visibles; separar estado solicitado del último `effective_mode` confirmado, que la vista local `GatewayAdmin` revisada no muestra hoy.
9. Inspeccionar CAT5, protección ambiental, alivio de tensión, batería, regulador, caja y polaridad.
10. Agregar CAD 3D y medidas si existen fuera del repositorio; no inferir parámetros de impresión.

## Fuentes y límites de auditoría

Corte 14-dic-2026: README e índices; manuales; arquitectura/protocolo; código, Kconfig y headers de nodo/gateway; informes de pruebas 7, 8, 11 y 13-dic; configuración/presets y catálogo de builds; archivos Circuito/ e imágenes; guía de respaldos y archivos hash de archivo; y checkout local de CimaInvernadero rama `test`, incluidos la vista Gateway, backend y pruebas. El README principal ahora indexa recursos visuales y documentos; sus SVG son referencias de firmware y no evidencia del cableado real. El usuario reportó una revisión de 86 Markdown con cero enlaces rotos y corrección de dos rutas. `API_GATEWAY_V1` está en `origin/test` y el README frontend en `origin/main`; no se trató esa presencia remota como despliegue.

Los cuatro archivos DESKTOP-BS27THB se retiraron del checkout después de comparar SHA-256 con una copia externa intacta; la ruta y el índice constan en [guía de respaldos](../../docs/guia-respaldos.md). Cinco `sdkconfig*.old` y tres snapshots previos del informe de Nodo 4 se archivaron con hashes en sus respectivos índices; los snapshots están en [respaldos de resultados](../../Pruebas/Resultados/respaldos/2026-12-13/README.md). Builds y respaldos se conservaron. Esta actualización documental no ejecutó pruebas, compilaciones ni flasheos. No se inspeccionó hardware actual, CAD/perfil de impresión, sesión autenticada o despliegue vivo; para los límites de la observación del 13-dic, véase [el informe Nodo 4](../../Pruebas/Resultados/Nodo4_modos_y_confirmaciones_2026-12-13.md).






