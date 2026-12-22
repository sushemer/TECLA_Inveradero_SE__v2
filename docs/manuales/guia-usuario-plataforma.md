# Guía de usuario de la plataforma web

**Corte de referencia:** 14 de diciembre de 2026.  
**Audiencia:** alumnado, responsable del invernadero y persona administradora de inventario.  
**Estado:** guía contrastada con el checkout local `CimaInvernadero`, rama `test`, y el repositorio firmware. El informe local del 12-dic reporta 16 suites/71 pruebas frontend y build web exitosos en entorno aislado; el informe del 13-dic registra 16/16 pruebas de UI Gateway para su propia corrida. No equivalen a prueba del sitio desplegado. No se inició sesión autenticada durante esta auditoría.

## 1. Acceso y perfiles

En el checkout local de CimaInvernadero existe una pantalla **Iniciar sesión**. El backend de esa revisión compara usuario/contraseña con una identidad administrativa común (`ADMIN_USER`/`ADMIN_PASSWORD`) y emite un token de sesión; no hay roles técnicos separados ni cuentas individuales en el código consultado. El nombre de usuario, contraseña y URL del sitio desplegado los debe proporcionar la persona administradora. No copies contraseña, sesión ni token a capturas o informes.

La documentación del proyecto separa estos recorridos:

| Perfil de uso documentado | Tareas |
|---|---|
| Consulta/alumnado | Abrir Inicio/plano; consultar estado, lecturas recientes e historial. |
| Encargado del invernadero | Mantener zonas, ubicación agronómica del nodo y estado administrativo del equipo. |
| Administrador técnico | Mantener inventario, asignaciones, identificadores y coordinación gateway/API. |

La separación por perfiles es una organización de manuales, no una barrera de permisos implementada. La revisión local usa una sesión común y la API no aísla administradores por propietario/tenant. El sitio desplegado no se verificó en esta tarea.

## 2. Consultar el plano y las lecturas

1. Inicia sesión con la cuenta asignada.
2. Abre Inicio o Plano si aparece en la navegación. Comprueba que la ubicación/zona seleccionada sea la que buscas.
3. Selecciona el nodo y compara nombre/ID, estado mostrado, estado de comunicación y hora de último reporte. En **Configuración → Gateways → Nodos vinculados** la revisión local muestra **Estado del nodo** junto con dos etiquetas de sincronización (gateway y revisiones reportadas por el nodo). Esa vista no demuestra que el estado del nodo sea el último modo confirmado físicamente; consulta la sección 5.
4. Abre Lecturas o Historial para revisar variable, valor, unidad, sensor, nodo y hora. Una lectura de humedad del sustrato expresada en porcentaje es una estimación SEN0193; no es porcentaje de carga de batería ni humedad volumétrica calibrada.
5. Si el nodo está en deep sleep, permite que llegue su siguiente ventana prevista. La web no despierta el nodo.

La relación de lecturas con zona deriva de la ubicación actual del nodo. El contrato no guarda una copia histórica de ubicación al capturar cada muestra: si se cambia un nodo de zona, las consultas históricas pueden mostrarlo bajo la nueva zona.

## 3. Entender estados y antigüedad

| Lo que se ve o se reporta | Cómo interpretarlo | Acción |
|---|---|---|
| Operativo | Estado administrativo deseado. No significa que el sensor ya esté midiendo o que haya conexión en este instante. | Confirma última presencia y lectura. |
| Inactivo | Estado administrativo; el firmware previsto deja de hacer muestreo productivo. No apaga la placa ni desconecta la pila. | Para apagar físicamente, usa el procedimiento seguro, no el selector web. |
| En mantenimiento | Estado administrativo que puede habilitar diagnóstico local. Las lecturas de mantenimiento no son telemetría productiva normal. | Revisa el gateway local y la nota de mantenimiento; no esperes que aparezca cada dato en historial central. |
| Recibiendo / reciente | Hubo presencia o heartbeat dentro de la ventana observada. | Confirma aparte la hora de una lectura del sensor. |
| Atrasado / sin comunicación | No llegó presencia nueva a tiempo. El contrato publicado calcula ausencia alrededor de dos intervalos de lectura; si falta el intervalo válido, usa 600 s. | Revisa alimentación, radio, gateway, red y hora del último reporte. No diagnostica por sí solo sensor desconectado. |
| Fallando | Proyección de conectividad para un nodo administrativamente operativo cuya presencia venció, según contrato. | Revisa enlace y telemetría por separado. |
| Sin inicializar | No hay el conjunto esperado de identidad/presencia inicial. | Completa asignación/provisionamiento antes de interpretar lecturas. |
| Salud de sensor | Estado de salud es distinto de estado administrativo. El contrato consultado dice que el API aún no recibe/persiste el enum de salud por sensor. | No infieras desconectado, error ni calibración solo por Operativo/Inactivo/Mantenimiento. |

La antigüedad puede mostrarse como tiempo desde el último reporte. Una lectura vieja no se vuelve reciente porque la página se recargue. Las lecturas también pueden tener hora de recepción del servidor y no hora exacta de captura si el nodo no tenía reloj sincronizado.

## 4. Administrar ubicación e inventario

Antes de editar, anota el nodo, gateway, zona actual, IDs, sensores asignados y motivo del cambio. Evita eliminar objetos que tienen historial.

### Ubicación del nodo

En la gestión de nodos, selecciona o edita la zona agronómica del nodo y guarda el cambio solo cuando verifiques la ubicación correcta. El modelo API relaciona dispositivo con zona y zona con ubicación. Un nodo puede no tener zona asignada.

La ubicación física del gateway se mantiene aparte. Cambiarla no mueve los nodos ni modifica asignaciones de radio. Cambiar la zona del nodo tampoco reasigna automáticamente el gateway. El historial no conserva una instantánea anterior de la ubicación, por lo que registra la fecha/motivo del movimiento fuera de la pantalla si se necesita trazabilidad histórica.

### Gateway, nodo y sensores

1. **Gateway:** el alta administrativa crea un gateway y devuelve una clave de API que se muestra una sola vez. Guárdala en el almacén de secretos autorizado. La ficha puede incluir nombre, MAC y ubicación física. La web no programa el ID/clave dentro del C5.
2. **Nodo:** la ficha SQL del dispositivo es distinta de firmware_node_id y de la MAC. Antes de vincular, registra el firmware_node_id provisionado y la MAC STA de la placa, y verifica que correspondan al equipo físico.
3. **Asignación:** vincula explícitamente el nodo SQL con un gateway. Un candidato visto por ESP-NOW no crea la asignación. Cambiar gateway/MAC/firmware ID requiere el flujo de revocación y nueva asignación para preservar historial.
4. **Sensor:** identifica la instancia física de sensor y asígnala al nodo con sensor_id, slot/sensor_firmware_id y canal físico. Un sensor retirado no debe volver a asignarse como operativo.
5. **Revisiones:** confirma estado del manifiesto/sincronización y que el nodo reporte las revisiones esperadas después de su ventana de conexión.

La revisión local de CimaInvernadero sí incluye campos para sensor SQL, ID de firmware y canal. Guardarlos confirma el registro solicitado en la plataforma; no comprueba el cableado ni significa que el gateway y el nodo hayan recibido el mapping. Consulta los estados de confirmación de abajo y el [contrato local de CimaInvernadero](https://github.com/ClubTECLA/CimaInvernadero/blob/test/docs/API_GATEWAY_V1.md). La copia pública de rama `test` puede diferir y no identifica el despliegue.

### Configuración del nodo y del gateway

En **Configuración → Gateways → Nodos vinculados**, **Lectura ambiental cada (segundos)**, los estados administrativos y la asignación de sensores forman parte del estado solicitado que publica el servidor. La página local del C5 configura su conexión Wi-Fi/URL base; no es la misma pantalla. Los intervalos de muestreo, consulta de gestión y margen de presencia son relojes distintos.

### 5. Seguir la confirmación de la configuración

En el checkout local revisado, la fila muestra **Estado del nodo**, la confirmación del gateway, el estado de revisiones del nodo y, si existe, la fecha **Gateway confirmó**. Los rótulos observados en el código son:

| Etiqueta en la interfaz | Qué significa | Qué puedes concluir |
|---|---|---|
| **Sin confirmación del gateway** | La plataforma aún no registra un acuse C5 para la revisión vigente. | Guardar en web o recibir HTTP 200 de `GET /manifest` no confirma que el gateway haya guardado/activado el manifiesto. |
| **Gateway recibió la configuración vigente** | La API registró el acuse autenticado del C5 para la revisión vigente, después de que el C5 descargó, validó, guardó en NVS y activó el manifiesto. | El gateway confirmó su copia; esto no demuestra que los nodos ya la aplicaron. |
| **Gateway tiene una configuración anterior** | El acuse registrado corresponde a una revisión previa a la solicitada. | La configuración vigente aún no está confirmada por el gateway. |
| **El nodo reporta las revisiones actuales** | En heartbeat el C5 reportó los hashes `manifest_revision_applied` y `assignment_revision_applied` que coinciden con los deseados. | El firmware informó que aplicó esas revisiones; no confirma una lectura reciente, calibración ni accionamiento físico. |
| **El nodo reporta revisiones anteriores** | Los hashes informados no coinciden con las revisiones deseadas actuales. | El nodo todavía reporta una configuración anterior. |
| **El nodo aún no reporta sus revisiones** | No hay hashes actuales del nodo para comparar, o no se recibieron. | No concluyas aplicación ni rollback. |
| **Vínculo revocado** | La asignación está revocada. | No significa que una placa se haya apagado o haya perdido alimentación. |

**Límite de la vista actual:** `Estado del nodo` procede del campo `dispositivo.estado`; la consulta local inspeccionada no devuelve `effective_mode` y el componente no muestra un “último modo confirmado” separado. Por tanto, no uses esa etiqueta como prueba del modo físico reciente. La presentación separada del estado solicitado y el último modo confirmado debe verificarse en la versión desplegada y queda como pendiente funcional/documental. Mientras falta un acuse, tampoco se puede concluir rollback ni aplicación.

Flujo: guardar en web crea el estado deseado → C5 consulta y valida el manifiesto → lo escribe en NVS y activa → C5 envía `POST /api/gateway/v1/manifest/ack` → el nodo recibe por ESP-NOW, valida, persiste y envía `MANIFEST_ACK` → en el siguiente heartbeat el C5 informa los hashes aplicados → la plataforma compara ambos pares de hashes. Un HTTP 200 de `GET /manifest` solo acredita respuesta HTTP. `MANIFEST_ACK` confirma el manifiesto, no una orden `COMMAND_CONFIG`.

**Actuadores:** el manifiesto actual no los incluye ni confirma su accionamiento. Guardar una regla, tarea o estado en web no demuestra que una bomba, válvula o relé haya recibido una orden o cambiado físicamente.

El contrato y la documentación del frontend se mantienen en el repositorio separado de la plataforma. Los enlaces describen código; no prueban por sí solos el sitio desplegado ni la recepción en una placa.

No confundas estas confirmaciones con el resultado individual de una lectura API: `accepted` = fila nueva, `duplicate` = ya procesada, `rejected` = no insertada. Un HTTP 2xx general o LED del C5 no confirma cada lectura.

## Alertas por correo

La web incluye una pantalla para administrar avisos por correo. El backend envía mensajes a los destinatarios habilitados cuando ocurre una alerta configurada. El correo no se usa como requisito de inicio de sesión en el código revisado, ni el ESP32 almacena las direcciones o credenciales de envío.

1. Con sesión administrativa, abre **Configuración → Alertas** y selecciona la ubicación.
2. Añade los correos destinatarios y habilita los que deban recibir avisos. Las reglas de la ubicación se comparten entre sus destinatarios activos.
3. Selecciona los nodos y habilita **Nodo sin comunicación** o **Nodo con batería baja**. Para batería, ajusta el umbral permitido y verifica que el nodo esté configurado como alimentado por batería y reporte un porcentaje válido y reciente.
4. Guarda los cambios. Para comprobar el servicio, usa **Verificar el correo**, escribe un destinatario y pulsa **Enviar prueba** cuando esté habilitado. Esta prueba no crea una alerta.
5. Revisa las incidencias y el estado del envío. Si aparece un fallo, pide al administrador técnico revisar el servicio y usa **Reintentar correo** cuando esté disponible.

**Pendiente** indica que el mensaje aún está en cola. **Correo enviado** indica que el proveedor aceptó el envío según el backend; comprueba la bandeja del destinatario para confirmar la entrega. **No se pudo enviar el correo** indica un fallo de envío. Una alerta puede existir aunque no se haya enviado correo. Si el servicio no está configurado en el servidor, la pantalla lo indica y la prueba queda deshabilitada.

El código admite Gmail API, SMTP y Resend según la configuración del backend. Las credenciales se guardan solo en el servidor. No se verificó aquí qué proveedor está activo en el despliegue ni la entrega real. Consulta `CimaInvernadero/docs/ALERTAS_CORREO.md` para configuración técnica y límites. Referencias de código local `frontend/src/components/Configuracion/AlertSubscriptions.js` y `backend/src/alerts/mailer.js` del repositorio CimaInvernadero.

## 6. Cuando el estado no coincide

- **Nodo operativo pero atrasado:** consulta antigüedad; después revisa alimentación, canal radio, estado local del C5 y manifest.
- **Candidato observado sin vínculo:** compara MAC y firmware_node_id con la ficha SQL y crea asignación explícita.
- **Mapeo guardado pero no llega lectura:** confirma que el canal está realmente presente en la asignación/manifiesto y que la respuesta por lectura incluye el sensor correcto.
- **Lectura central sin historial/plano:** comprueba filtros de ubicación, variable, hora, unidad y sensor. El dashboard debe revisarse con sesión vigente.
- **Cambio administrativo sin respuesta física:** espera la ventana del nodo; el C5 no puede despertar por radio a un nodo en sueño profundo.
- **Nodo sin reporte tras apagado/reinicio:** revisa boot/último heartbeat y espera el intervalo configurado; no fuerces varios cambios de estado mientras el nodo está offline.

Para el Nodo 4, revisa la [cronología de pruebas](manual-evaluacion-sistema.md#3-pruebas-del-nodo-4-esp32-wroom-devkit--ads1115--sen0193--c5) y sus [resultados](../../Pruebas/Resultados/README.md). La prueba del 11-dic confirma A0 persistida en Railway, pero no valida otras sondas ni el dashboard visual.

## 7. Fuentes y límites

- [Contrato API Gateway v1 publicado](https://github.com/ClubTECLA/CimaInvernadero/blob/test/docs/API_GATEWAY_V1.md). Es la rama test; consulta el despliegue antes de asumir que coincide.
- [Manual técnico del administrador](administrador-tecnico.md).
- [Manual de evaluación integrado](manual-evaluacion-sistema.md).
- Taller 7: [actividad de consulta de lecturas](../Talleres/Taller_7/imgs/Diagrama_2_Actividad_Consulta_Lecturas.png), [secuencia del caso](../Talleres/Taller_7/imgs/Diagrama_4_Secuencia_Completa.png) y [registro de dispositivo](../Talleres/Taller_7/imgs/Diagrama_3_Registrar_Dispositivo.png). Son diagramas de taller, no capturas de la aplicación actual.

La versión local de UI/backend y los textos de estado se encontraron en el checkout hermano `CimaInvernadero` (rama local `test`, con cambios sin publicar). El informe del 13-dic registra una observación de Monitorin de las etiquetas de gateway y nodo; también registra que el panel local del C5 mostró cero reportes en el arranque posterior. No se verificaron sesión, producción, migración/despliegue ni un heartbeat físico reciente posterior al cambio. Esta guía explica el código/modelo local y no certifica que esa versión esté publicada.
