# Software embebido: recorrido, configuración y API

Este documento explica las partes de software que corren en los nodos y el gateway. Es complementario al [manual de administración técnica](administrador-tecnico.md), que contiene pasos de mantenimiento físico, batería, LED y diagnóstico. El contrato de la aplicación central está en [`docs/API_GATEWAY_V1.md`](https://github.com/ClubTECLA/CimaInvernadero/blob/test/docs/API_GATEWAY_V1.md) del [repositorio web/API](https://github.com/ClubTECLA/CimaInvernadero); la rama publicada `test` puede diferir del checkout local y del despliegue.

**Actualización de evidencia:** el estado del 7-dic que sigue en algunas secciones quedó superado en alcance por la corrida del 11-dic: Nodo 4 A0 llegó a Railway 11 veces seguidas; el resto de canales, ACK de órdenes, sleep/wake y dashboard siguen sin validar. Consulta la [cronología separada](manual-evaluacion-sistema.md#3-pruebas-del-nodo-4-esp32-wroom-devkit--ads1115--sen0193--c5); no combines las imágenes del 7-dic con la del 11-dic.

Para detalles específicos de hardware, usa las guías separadas del [gateway C5](gateway-c5.md), [Nodo 2 C3](nodo2-c3.md), [Nodo 4 WROOM](nodo4-wroom.md) y [alimentación/cableado](alimentacion-cableado.md). Así el contrato de firmware/API de esta guía no se confunde con el montaje físico de una placa concreta.

## 1. Qué programa vive en cada dispositivo

| Equipo | Proyecto ESP-IDF | Responsabilidad | Estado de integración |
|---|---|---|---|
| Nodo ESP32-C3 (perfil Nodo 2) | `firmware/nodo/` con target `esp32c3` | Muestrea DHT22/VEML7700 y divisor de batería según las opciones del build; comunica con C5 solo si la ruta ESP-NOW está habilitada en ambos extremos. | Perfiles/pines están documentados; la imagen de prueba del Nodo 4 no validó estos sensores del C3. |
| Nodo ESP32-WROOM-32 (perfil Nodo 4) | `firmware/nodo/` con target `esp32` | ADS1115/SEN0193, estado del nodo y respuesta a solicitudes del gateway según las opciones compiladas. | Hubo prueba ADS/SEN0193 parcial el 7-dic y envío de A0 a API el 11-dic; ver cronología. |
| Gateway Waveshare ESP32-C5-WIFI6-KIT-N16R8 | `firmware/gateway/` con target `esp32c5` | Página local, Wi-Fi, recepción ESP-NOW, registro/manifiesto, colas, diagnósticos y cliente API optativo. | A0 llegó a API el 11-dic; otras rutas, órdenes/manifiesto y dashboard siguen sin verificación integral. |

En los tres casos, una carpeta `Pruebas/` o build histórico no se considera parte del firmware activo salvo que el `CMakeLists.txt` de ese proyecto la incluya explícitamente. El protocolo de radio y las librerías compartidas están bajo `firmware/protocol/` y `firmware/comun/`.

## 2. Recorrido de arranque a pantalla web

```mermaid
sequenceDiagram
  participant N as Nodo ESP32
  participant C as Gateway ESP32-C5
  participant A as API CimaInvernadero
  participant D as MySQL
  participant W as Web
  N->>C: Aviso/heartbeat ESP-NOW (si radio habilitada)
  C->>C: Valida allowlist, revisión, slots y estados
  C->>N: Configuración o solicitud de medición (cuando está autorizada)
  N->>C: Lectura/ACK de aplicación
  C->>A: POST telemetría con mapping central (si integración habilitada)
  A->>D: valida y persiste por sensor/tipo
  W->>A: GET historial, lecturas recientes, ubicación y nodos
```

**La flecha no confirma una prueba.** El código puede implementar una llamada sin que un build ESP-IDF la incluya, y un build puede funcionar sin que API/BD la hayan aceptado. Registra cada etapa con su evidencia.

## 3. Módulos de software y qué modificar

| Si se necesita cambiar… | Revisar primero | Evitar modificar a ciegas |
|---|---|---|
| Selección de sensores/pines | `firmware/nodo/src/Kconfig.projbuild`, `firmware/nodo/src/configuracion/`, `firmware/nodo/src/sensors/` y sus README. | Un pin basándose solo en el número del nodo. C3 y WROOM no comparten todo el pinout. |
| Lectura, filtro y calibración SEN0193 | `firmware/nodo/src/sensors/lectura_sensores.c`, configuración por canal y política de medidas. | Copiar los endpoints A3 a otra sonda; cada canal requiere su propia calibración y prueba eléctrica. |
| Gestión radio/identidad | `firmware/protocol/`, `firmware/nodo/src/radio/`, `firmware/nodo/src/configuracion/`, `firmware/gateway/src/radio/` y `src/registro/`. | Confundir MAC, ID SQL, `firmware_node_id`, slot y `sensor_id`. |
| Ingesta API | `firmware/gateway/src/aplicacion/inicio_gateway.c`, `firmware/gateway/src/telemetria/` y el contrato web/API. | No busques `src/backend_http/`: esa ruta no existe en este checkout. Cambiar nombres/campos JSON en un solo lado; la respuesta debe resolver cada lectura. |
| Página local del C5 | `firmware/gateway/src/red/servidor_web/`. | Confundir el API local `192.168.4.1` con el API central de CimaInvernadero. |
| Intervalo/sueño/batería | `firmware/nodo/src/power/`, Kconfig del nodo/gateway y `firmware/comun/operacion/`. | Tratar el voltaje o porcentaje estimado como capacidad calibrada de batería. |

Antes de editar, lee el `README.md` del módulo; antes de compilar, comprueba los `SRCS` del CMake para confirmar que el archivo participa en el target activo. Los `sdkconfig` locales y `*-local.h` pueden tener IDs/secretos y no deben incorporarse al repositorio.

## 4. Identidades que deben coincidir

| Nombre | Quién lo asigna | Uso | Dónde se valida |
|---|---|---|---|
| `gateway_id` | Base de datos/API | Identifica el C5 ante el backend. | Header `X-Gateway-Id`; secreto correspondiente. |
| `nodo_id` / `dispositivo_id` | Base de datos | Ficha lógica del nodo en la web. | Mapeo de sensor y lecturas API. |
| `firmware_node_id` | Provisionamiento de firmware/administración | Identifica al nodo en radio/manifest. | Debe coincidir con el vínculo central del gateway. |
| MAC STA del nodo/gateway | Hardware Wi-Fi | Dirección de transporte ESP-NOW. | Leer/imprimir en la placa y registrar; no es secreto ni autenticación suficiente. |
| `sensor_id` | Base de datos | Instancia física de sensor para las lecturas. | Traducción del C5 desde slot/canal. |
| `sensor_firmware_id` + `canal` | Perfil de firmware y mapping web | Nombre estable del slot y conexión física. | Manifiesto y configuración de sensor del nodo. |
| `boot_id` + `seq` | Firmware en cada arranque/evento | Dedupe y correlación de reintentos/ACK. | Payload, logs y endpoint. |

No reasignes `firmware_node_id` porque cambiaste de ESP32; primero documenta una sustitución de placa y luego actualiza MAC/vínculo con el administrador de la API.

## 5. Contratos HTTP del C5

El C5 que use la API central se autentica con `X-Gateway-Id` y `X-Gateway-Key`. Los POST llevan JSON. Los nombres siguientes vienen del contrato de la rama local web/API y deben cotejarse con el backend desplegado antes de usarlos en campo.

| Método y ruta base API | Propósito |
|---|---|
| `GET /gateway/v1/manifest` | Obtener asignaciones autorizadas, sensores, tipos de dato, estados/revisiones y medición configurada. |
| `POST /gateway/v1/heartbeat` | Reportar presencia fresca y revisiones que el nodo confirmó. No sustituye la lectura ambiental. |
| `POST /lecturas` | Guardar lecturas vinculadas a `boot_id`, secuencia y revisions; el prefijo base `/api` puede formar la URL final `/api/lecturas`. |
| `GET /gateway/v1/commands/pending` | Buscar órdenes activas asociadas al gateway/nodo. |
| `POST /gateway/v1/commands/{id}/lease` | Reservar una oportunidad de despacho vigente. |
| `POST /gateway/v1/commands/{id}/dispatch` | Consumir autorización de un envío de radio. |
| `POST /gateway/v1/commands/{id}/ack` | Confirmar `RECEIVED`, `APPLIED`, `REJECTED` o resultado desconocido según correlación y reglas del contrato. |
| `POST /gateway/v1/discovery/candidates` | Reportar nodos vistos que aún no están asignados; esto no los autoriza. |

Hay endpoints locales distintos bajo `http://192.168.4.1/api/`, por ejemplo `/nodes`, `/averages`, `/local-readings`, `/config/network` y `/config/battery`. No confundas esas rutas de la página del C5 con las rutas `/api/...` del servidor central.

**Mapeo en checkout local:** la revisión actual del formulario de CimaInvernadero envía `sensor_id`, `sensor_firmware_id` y `canal`, y el backend/manifiesto conserva esos campos. El código del gateway/nodo traduce identificadores de slot/canal según capacidades y snapshot. Guardar “Mapeo” confirma estado deseado en web; no confirma que el canal coincida con el cableado ni que el gateway/nodo aplicaran esos hashes. Falta compilar y comprobar todos los canales en placa. Véanse la [confirmación del manifiesto](guia-usuario-plataforma.md#5-seguir-la-confirmacion-de-la-configuracion) y la [cronología del Nodo 4](manual-evaluacion-sistema.md#3-pruebas-del-nodo-4-esp32-wroom-devkit--ads1115--sen0193--c5).

### Una respuesta HTTP no basta

- HTTP 2xx de `pending` significa que el sondeo fue atendido, no que una orden se ejecutó.
- El lease y `dispatch` son pasos de autorización; el nodo debe recibir/validar el comando y persistir la configuración.
- `RECEIVED` es ACK de aplicación, distinto del callback MAC. `APPLIED` debe corresponder al `command_config_revision_target` esperado.
- En lecturas, inspecciona resultado **por cada sensor/tipo**: `accepted`, `duplicate` y `rejected` tienen efectos diferentes. `rejected` no es éxito de almacenamiento.
- Un ACK de radio de recepción local encola la muestra en RAM; reiniciar el C5 puede perderla. Verifica después API, BD e Historial.

### Estado del intervalo y confirmación

El contrato y backend local aceptan `sample_interval_s` entero entre 30 y 65 535 s; la telemetría conserva `intervalo_lectura_segundos` como alias. El código del firmware representa la cadencia en 16 bits y rechaza menos de 30 s. La vista Gateway incluye **Lectura ambiental cada (segundos)** y el valor forma parte del manifiesto deseado. Guardar el vínculo no confirma que el C5 lo persistió/activó ni que el nodo lo aplicó. La cadencia en la plataforma desplegada y su sincronización en placa siguen sin verificarse; distingue estado solicitado, acuse del gateway y hashes del nodo como indica la [guía web](guia-usuario-plataforma.md#5-seguir-la-confirmacion-de-la-configuracion).

## 6. Ciclo de desarrollo ESP-IDF

Trabaja desde la raíz del repositorio con el entorno ESP-IDF instalado/activado. Usa una carpeta de compilación y `sdkconfig` distintos por cada combinación de placa y perfil. Los pasos mínimos son:

```powershell
$repo = (Get-Location).Path
$build = "$env:USERPROFILE\Documents\CodexBuilds\Invernadero\nodo4-wroom"
Set-Location "$repo\firmware\nodo"
idf.py -B $build set-target esp32
idf.py -B $build menuconfig
idf.py -B $build build
idf.py -B $build -p COMx flash monitor
```

Para C3 selecciona `esp32c3`; para el C5, cambia al proyecto `firmware/gateway` y usa `esp32c5`. Sustituye `COMx` por el puerto realmente detectado. `flash` escribe la placa y puede interrumpir una prueba: primero guarda resultados y anota qué configuración/binario se va a grabar.

Para cambios de sensores: compara menú Kconfig con el cableado y el manifiesto. Para habilitar radio necesitas nodo y gateway compatibles, MAC STA del C5 en configuración del nodo, país/canal compatible, ID técnico provisionado, link explícito central y mapping exacto de cada canal. Mantén radio apagada si solo se hace prueba USB/local.

## 7. Lo observado en el Nodo 4 + C5 el 7 de diciembre

Ese día hubo **dos imágenes y dos pruebas diferentes**. No combines sus resultados:

| Imagen/ensayo | Qué se confirmó | Qué no se confirmó |
|---|---|---|
| Radio sin sensores, intervalo 30 s, deep sleep deshabilitado | C5 recibió avisos ESP-NOW del ID técnico 4 y los clasificó candidato sin vincular. La página local indicó 0 nodos, registro inválido y router sin conexión. | Manifiesto autorizado, medición ADS, comandos de estado, ACK `APPLIED`, API o web. |
| ADS1115/SEN0193, ESP-IDF 5.5.2, WROOM, I²C 32/33 y dirección 0x48 | A0–A3 leídos físicamente; solo A3 produjo ~0.19 % estimado y hubo confirmaciones de recepción local en gateway en ciclos 2–4. A0 se omitió por fuera de extremo; A1/A2 no tenían calibración. | Ingesta central, historial web, resultado útil para riego, calibración final o batería calibrada. |

Detalles y capturas/logs de cada resultado están en [`Pruebas/Resultados/`](../../Pruebas/Resultados/). La recepción local del gateway no confirma ingreso al API. La rama local del Cima API puede contener el contrato/handlers mientras la integración física HTTP siga sin prueba.

## 8. Checklist para liberar un cambio

Antes de decir “el equipo funciona”, registra cada respuesta por separado:

1. Revisión del hardware y perfil, pines y sensores realmente conectados.
2. Commit, versión ESP-IDF, target y `sdkconfig` sanitizado.
3. Compilación del proyecto activo y hash del binario.
4. Identidad correcta y configuración Kconfig validada.
5. Lectura local: canal, estado eléctrico, valor, unidad, validez y hora.
6. Radio: candidato/vínculo, recepción, ACK MAC y ACK de aplicación por separado.
7. Comando: pending → lease → dispatch → recepción → aplicación NVS → ACK central.
8. Telemetría: JSON aceptado y outcome por cada sensor/tipo.
9. Base de datos y web: nodo, sensor, unidad, captura/recepción y ubicación correctos.
10. Pérdida Wi-Fi, reinicio, sueño y reintentos; anota qué información vive solo en RAM.

La instalación física permanente, el enclosure exterior y la ruta CAT5 quedan en `docs/manuales/hardware-primer-equipo.md` del checkout web/API; para una explicación para usuarios, usa `docs/manuales/tutorial-video.md`. Ambos archivos locales pueden no estar publicados todavía en la rama `test` del [repositorio CimaInvernadero](https://github.com/ClubTECLA/CimaInvernadero).

