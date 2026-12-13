# Manual del administrador técnico del sistema embebido

Este manual es para quien mantiene nodos, gateway, firmware, asignaciones de sensores y la conexión con el API. El encargado del invernadero administra la representación del sitio y sus estados cotidianos; el alumnado consulta información. No uses este manual como procedimiento de instalación de campo.

**Actualización posterior:** el 11-dic-2026 se comprobó persistencia API de SEN0193 A0 del Nodo 4; esto actualiza las notas del 7-dic que dicen que API/web no se había verificado, solo para ese canal y esa corrida. No valida órdenes, otros canales ni dashboard. Consulta la [cronología del Nodo 4](manual-evaluacion-sistema.md#3-pruebas-del-nodo-4-esp32-wroom-devkit--ads1115--sen0193--c5).

## 1. Fuentes de verdad y límites

- Este repositorio contiene firmware ESP-IDF, protocolo de radio y documentación embebida.
- La aplicación, API y base de datos viven en [CimaInvernadero](https://github.com/ClubTECLA/CimaInvernadero). Un endpoint presente en código no demuestra que la versión esté desplegada.
- Usa [Estado candidato](../../firmware/STATUS_CANDIDATO.md) para distinguir código, pruebas en PC y validación física. Hay documentación histórica con estados de sensores y protocolos que puede diferir de cambios recientes; antes de actualizar una guía, revisa el target CMake, `menuconfig`, el manifiesto y el código activo.
- Los nombres Nodo 2 y Nodo 4 son perfiles/equipos de prueba. La identidad de firmware, ID web, MAC de radio, zona y sensor SQL son campos distintos.
- No incluyas credenciales ni MAC privadas en documentos públicos, capturas o commits.

## 2. Perfiles de banco de referencia; montaje físico por confirmar

Para entender cada unidad sin mezclar pines, pruebas ni responsabilidades, abre primero la [guía del gateway C5](gateway-c5.md), la [guía del Nodo 2 C3](nodo2-c3.md), la [guía del Nodo 4 WROOM](nodo4-wroom.md) o la guía común de [alimentación y cableado](alimentacion-cableado.md). El [inventario visual](inventario-hardware.md) sirve para volver al mapa general.

Los perfiles siguientes no describen necesariamente una sola unidad montada. Las pruebas físicas del 7 de diciembre de 2026 se hicieron con Nodo 4 + C5, en dos imágenes distintas; no confirman qué imagen quedó instalada después ni que Nodo 2, Nodo 4 y C5 estén integrados como equipo de campo. Coteja etiquetas, revisión de placa, sensores conectados, cableado y batería antes de llamar a cualquiera de ellos “primer equipo instalado”.

Confirma cada unidad contra la etiqueta y el cableado antes de compilar:

| Función | Perfil de banco documentado | Notas |
|---|---|---|
| Gateway | Waveshare ESP32-C5-WIFI6-KIT-N16R8 | La radio, la página local y las llamadas API se configuran en el proyecto `firmware/gateway/`. |
| Nodo 2 | ESP32-C3, DHT22, VEML7700 y divisor de batería | Perfil sugerido para prueba inicial; confirmar pines, identidad, sensores y build local. |
| Nodo 4 | ESP32-WROOM-32, ADS1115 y SEN0193 | Puede llevar hasta cuatro entradas SEN0193. Confirmar las sondas conectadas; cada entrada debe tener mapping explícito. |

DHT22 mide temperatura y humedad relativa; VEML7700 mide iluminancia (lux, no PAR); SEN0193 entrega una señal analógica que el nodo lee mediante ADS1115. El voltaje en mV es diagnóstico local del nodo; al gateway se prepara una humedad estimada en porcentaje solo si pasa validación y calibración del canal. Las dos pruebas físicas del 7 de diciembre fueron imágenes separadas: una aisló la recepción de radio sin sensores y otra midió ADS/SEN0193. El informe por canal describe la segunda; ninguna valida la API ni el porcentaje como medida de riego.

## 3. Recorrido y estados de confirmación

```text
Sensor → firmware del nodo → trama ESP-NOW → validación y cola del gateway
       → API autenticada → respuesta por lectura → base de datos → aplicación web
```

Confirma cada etapa separada:

1. **Lectura local:** el log indica sensor presente, muestra válida y unidades esperadas.
2. **Radio:** el gateway recibe una trama; el callback MAC solo confirma entrega a nivel de enlace. El ACK de aplicación y el estado del protocolo confirman el resultado lógico.
3. **Cola del gateway:** la trama pasa validación, mapping por manifiesto y cola. La cola de telemetría vive en RAM; un reinicio puede perder lo pendiente.
4. **API:** el gateway recibe una respuesta HTTP y un resultado JSON válido para cada lectura. Un HTTP 2xx general no garantiza por sí solo que cada ítem haya sido aceptado.
5. **Web/base de datos:** comprueba el registro central por nodo, sensor, tipo de dato, unidad y hora. El indicador LED local o el panel local no sustituyen este paso.

### Evidencia del primer enlace físico (7 de diciembre de 2026)

| Comprobación | Resultado observado | Qué demuestra |
|---|---|---|
| Nodo 4 ESP32-WROOM en COM4 | Se grabó la aplicación de prueba de radio, conservando NVS y la identidad previamente provisionada; la verificación del flasheo pasó. El nodo anunció cada 30 s, sin sueño profundo. | Prueba física del perfil de radio del Nodo 4; no equivale al firmware de campo ni valida sensores. |
| Gateway ESP32-C5 | La consola recibió varias tramas del ID técnico 4 y las clasificó como candidato observado/sin vincular. | El enlace de recepción ESP-NOW entre esas dos placas funcionó durante la prueba. |
| Estado del gateway | Página local: cero nodos vinculados, registro local inválido y router desconectado. El SSID guardado no apareció en el escaneo disponible. | El gateway no tenía manifiesto autorizado para aceptar ese nodo ni para enviarle configuración. |
| Órdenes de estado | No se enviaron cambios ni se obtuvo ACK `APPLIED`. El Nodo 4 no inició lecturas ADS en esta prueba. | La recepción de radio sí quedó probada; despacho, aplicación y confirmación de comandos siguen pendientes. |
| API/BD/web | No se confirmó una lectura nueva en la API ni en CimaInvernadero. | No fue una prueba extremo a extremo. |

Para repetir la prueba de órdenes, primero restablece la red que espera el C5; confirma en su página local router conectado y manifiesto válido; comprueba que el vínculo SQL/`firmware_node_id`/MAC corresponda a la placa COM4; después cambia **un solo** estado desde la plataforma y sigue la secuencia `pending → lease → dispatch → ACK`, log de recepción en nodo, ACK de aplicación y estado reflejado en web. Repite para cada estado con el mismo nodo y registra hora y evidencia. No interpretes un 2xx del sondeo ni una trama candidata como aplicación de la orden. El registro de laboratorio y los hashes se guardaron fuera del repositorio; no copies IDs/MAC ni secretos a documentación pública.

### Evidencia independiente de ADS/SEN0193 (7 de diciembre de 2026)

En otra imagen de prueba del Nodo 4 se habilitaron ADS1115 y divisor de batería; DHT22 y VEML7700 quedaron desactivados. La imagen se compiló para ESP32-WROOM con ESP-IDF 5.5.2 y se escribió solo en la partición de aplicación, conservando NVS. El informe [Nodo 4: ADS1115 y SEN0193](../../Pruebas/Resultados/Nodo4_SEN0193_2026-12-07.md) registra muestras por canal, validación del porcentaje y límites. La recepción local que allí se observó no confirma manifiesto, comandos ni POST a la API. No se sabe por estas notas cuál de las dos imágenes quedó instalada después.

## 4. Contrato API del gateway

El gateway concatena la URL base configurada con rutas relativas. En la integración descrita, las llamadas de gestión llevan `X-Gateway-Id` (ID SQL del gateway) y `X-Gateway-Key` (secreto individual); los POST envían JSON. Si la URL base termina en `/api`, `URL base + /lecturas` produce `/api/lecturas`. Revisa el prefijo y la ruta final antes de usarlo.

| Método/ruta relativa | Uso |
|---|---|
| `GET /gateway/v1/manifest` | Descarga asignación autorizada de nodos, sensores, slots y estados. El gateway valida la revisión y conserva la última copia válida en NVS. |
| `POST /lecturas` | Envía una trama ya mapeada a lecturas API. La respuesta debe resolver cada lectura con sensor/tipo y resultado; solo entonces se libera el elemento de la cola. |
| `POST /gateway/v1/heartbeat` | Informa modo, secuencia y revisiones de configuración aplicadas por los nodos. |
| `GET /gateway/v1/commands/pending` | Consulta órdenes administrativas pendientes. La implementación actual reconoce órdenes de configuración de nodo compatibles. |
| `POST /gateway/v1/commands/{id}/lease` y `/dispatch` | Obtiene un lease vigente y autorización de envío antes de transmitir una orden por radio. |
| `POST /gateway/v1/commands/{id}/ack` | Informa etapa recibida/aplicada/rechazada o resultado desconocido. |
| `POST /gateway/v1/discovery/candidates` | Informa candidatos observados. Descubrir una MAC no crea una asignación automática. |

El contrato provisional detallado se encuentra en `docs/API_GATEWAY_V1.md` del checkout de [CimaInvernadero](https://github.com/ClubTECLA/CimaInvernadero), rama local `test`. Describe la respuesta de cada ruta, los estados por lectura, el manifiesto, las órdenes y las reglas de aceptación. Que el documento y el backend local existan no demuestra que ese commit esté desplegado ni que el equipo físico esté integrado.

Forma de telemetría que espera el contrato central (revisiones abreviadas aquí solo para mostrar la estructura):

```json
{
  "dispositivo_id": 42,
  "firmware_node_id": 70001,
  "boot_id": "4d8b49e4-3fc4-423c-912a-58ac68219eaf",
  "seq": 19,
  "sample_uptime_ms": 834500,
  "time_quality": "UNSYNCED",
  "sample_interval_s": 600,
  "manifest_revision": "<SHA-256 del manifiesto>",
  "assignment_revision": "<SHA-256 de la asignación>",
  "bateria_porcentaje": 67,
  "lecturas": [
    {
      "sensor_id": 81,
      "sensor_firmware_id": "dht22-1",
      "canal": "gpio4",
      "tipo_dato_id": 1,
      "dato": 23.5,
      "unidad": "°C"
    }
  ]
}
```

`dispositivo_id` y `sensor_id` son IDs SQL; `firmware_node_id`, `sensor_firmware_id` y `canal` enlazan esa lectura con el equipo/ranura reportada por firmware. `boot_id` y `seq` hacen que un reintento pueda reconocerse como duplicado. Las dos revisiones evitan asociar una muestra con un mapping distinto al usado cuando se capturó. `sample_uptime_ms` es tiempo monotónico desde el arranque; con `UNSYNCED` no representa una hora civil y el API registra el momento de recepción. Para `SYNCED`, el contrato exige `captured_at` UTC.

El contrato/API local acepta `sample_interval_s` como entero de **30 a 65 535 segundos**; `intervalo_lectura_segundos` se conserva como alias para telemetría. El firmware activo también representa el intervalo en 16 bits y rechaza valores menores de 30 s. En el checkout local de CimaInvernadero, la vista Gateway incluye **Lectura ambiental cada (segundos)** y lo guarda como estado deseado del manifiesto. El rango y formulario local no prueban que esté desplegado ni que el gateway/nodo hayan sincronizado o aplicado una cadencia. Sigue las confirmaciones descritas en la [guía de usuario web](guia-usuario-plataforma.md#5-seguir-la-confirmacion-de-la-configuracion).

Una respuesta válida de telemetría debe traer `schema_version: 1`, `accepted: true` y un objeto en `items` por cada lectura, con `sensor_id`, `tipo_dato_id` y `status` igual a `accepted`, `duplicate` o `rejected`. Para `rejected` debe venir `reason`. El firmware puede retirar el frame de su FIFO cuando todos los ítems tienen un resultado final; eso **no significa que todos fueron almacenados**. Revisa el resultado por sensor: `rejected` se registra en log/auditoría, `duplicate` indica que ya se había procesado y solo `accepted` confirma inserción nueva. Para el contrato central, HTTP 201 indica al menos una inserción; HTTP 200 puede significar que todo el lote fue duplicado o rechazado.

El panel del **gateway local** no es este API central. Sus rutas documentadas incluyen `/api/nodes`, `/api/averages`, `/api/local-readings` y `/api/config/network`; en el firmware reciente, `/api/config/battery` consulta/guarda los cortes e intervalos según batería desde la red local. No publiques el SSID, contraseña ni clave gateway en esta guía.

## 5. Preparar y ajustar una unidad

Antes de cambiar configuración, anota el equipo físico, revisión del hardware, commit del firmware, configuración previa y motivo del cambio.

1. **Identidad:** provisiona un `firmware_node_id` único y anota aparte el ID web correspondiente. No derives uno del otro ni de la MAC.
2. **Registro de radio:** habilita ESP-NOW en nodo y gateway; las configuraciones locales de referencia pueden dejarlo apagado. Ambos extremos deben usar el formato de trama y región/canal compatibles.
3. **Sensores y pines:** usa `idf.py menuconfig` del target activo para habilitar cada sensor y configurar GPIO/dirección/canal. No asumas que el número del nodo selecciona perfil o pines. No compiles un prototipo de `Pruebas/` como si fuera el proyecto productivo.
4. **Batería del nodo:** revisa divisor, pin ADC, resistencias y química de batería. El porcentaje inicial es una estimación; compáralo con multímetro en cada placa. La interpolación documentada asume una química concreta y no debe reutilizarse sin confirmación.
5. **API del gateway:** configura ID SQL, clave individual, Wi-Fi y URL base por el canal local de secretos. Espera el manifiesto validado y comprueba su origen/revisión en la página local.
6. **Asignación administrativa:** el checkout local de CimaInvernadero envía `sensor_id`, `sensor_firmware_id` y `canal` y el contrato conserva los tres. Un guardado crea el mapping deseado; no valida que el canal ingresado corresponda al cableado ni confirma que el gateway o el nodo ya lo hayan recibido. Sigue las etapas de manifiesto y hashes de la [guía de usuario web](guia-usuario-plataforma.md#5-seguir-la-confirmacion-de-la-configuracion) y exige evidencia de lectura antes de declarar el mapping probado en hardware.
7. **Intervalos:** el contrato/API local admite 30–65 535 s y la vista Gateway incluye **Lectura ambiental cada (segundos)** en el vínculo. Guardarlo modifica el estado deseado del manifiesto; no confirma aplicación en nodo. El rango y control en el checkout no prueban que esté en el despliegue. El mínimo de 30 s se usó en banco, no es una recomendación de campo. Evalúa autonomía, latencia y frecuencia de actualización antes de fijar una cadencia de campo.
8. **Compilar y flashear:** usa las instrucciones del README de cada proyecto y una configuración guardada por target/placa. Conserva el binario y anota hash/fecha/commit. No flashees una placa que esté en una sesión de medición sin cerrar el registro de esa prueba.
9. **Comprobar:** prueba primero cada nodo solo y después en conjunto. Sigue el acuse de manifiesto (estado deseado, gateway confirmado, hashes de nodo) y el recorrido de telemetría por separado; guarda capturas/logs sin credenciales.

Ejemplo de ciclo ESP-IDF en PowerShell, iniciado desde la raíz de este repositorio y con el entorno ESP-IDF ya activado. Cambia el puerto por el real; conserva un build independiente por target:

```powershell
$repo = (Get-Location).Path

# Nodo 4: ESP32-WROOM
Set-Location "$repo\firmware\nodo"
$buildNodo4 = "$env:USERPROFILE\Documents\CodexBuilds\Invernadero\nodo4-wroom"
idf.py -B $buildNodo4 set-target esp32
idf.py -B $buildNodo4 menuconfig
idf.py -B $buildNodo4 build
idf.py -B $buildNodo4 -p COM4 flash monitor

# Gateway: Waveshare ESP32-C5-WIFI6-KIT-N16R8
Set-Location "$repo\firmware\gateway"
$buildC5 = "$env:USERPROFILE\Documents\CodexBuilds\Invernadero\gateway-c5"
idf.py -B $buildC5 set-target esp32c5
idf.py -B $buildC5 menuconfig
idf.py -B $buildC5 build
idf.py -B $buildC5 -p COMx flash monitor
```

En `menuconfig`, contrasta cada opción con el diagrama del hardware y el manifiesto acordado; no copies a ciegas el `sdkconfig` de la prueba. Revisa primero `idf.py build` y el puerto detectado. `flash monitor` escribe el firmware de la placa y puede cortar la sesión de medición; guarda evidencia y cierra cualquier prueba en curso antes de ejecutarlo. Si el target/configuración no compila, no intentes “arreglar” el equipo cambiando pines al azar: conserva el log y vuelve a la configuración conocida.

Para identidad y comandos UART, consulta [identidad, enrolamiento y perfiles](../arquitectura/04-identidad-enrolamiento-perfiles.md). Habilita la consola de provisioning solo durante acceso físico autorizado; desactívala en builds de campo.

### Secuencia de ajuste para el par inicial Nodo 4 + C5

Sigue este orden para el banco observado; confirma los datos desde etiquetas y logs de cada unidad. No copies una MAC de otra placa.

1. **Identifica las placas y el build:** anota puerto `COMx`, chip, revisión física, commit y configuración. El Nodo 4 de la prueba del 7 de diciembre era ESP32-WROOM en COM4; el gateway es Waveshare ESP32-C5-WIFI6-KIT-N16R8. Mantén carpetas de compilación distintas para `esp32` y `esp32c5`.
2. **Comprueba el perfil real de medición:** el Nodo 4 usa ADS1115 y entradas A0–A3 para SEN0193 en el perfil actual. Confirma dirección I²C, pines SDA/SCL, cantidad de sondas conectadas y que cada salida analógica esté dentro de VDD del ADS1115. No anuncies canales instalados que no existen físicamente.
3. **Ajusta radio e identidad:** habilita ESP-NOW en ambos builds; lee la MAC STA impresa por cada placa; introduce en el nodo la MAC STA real del C5, país/rango regional compatible y `firmware_node_id` provisionado. El ID técnico del firmware, el ID SQL del nodo y la MAC son tres datos distintos.
4. **Crea la asignación central:** registra el gateway en Cima, vincula nodo SQL ↔ `firmware_node_id` ↔ MAC STA y configura únicamente los mappings de sensores físicos: slot, nombre firmware, canal, sensor SQL, variable y unidad. Verifica que la revisión/hash del manifiesto coincida con el equipo.
5. **Provisiona el gateway sin subir secretos:** coloca ID SQL y clave individual en `firmware/gateway/src/configuracion/gateway_config.local.h` (archivo ignorado por Git). Para abrir su página local, conecta el equipo de configuración al SoftAP usando los valores locales `TECLA_GATEWAY_LOCAL_AP_SSID` y `TECLA_GATEWAY_LOCAL_AP_PASSWORD`, y abre `http://192.168.4.1/`; desde **Conexión** configura Wi-Fi y URL base. No supongas un SSID/clave predeterminados ni los copies a capturas o bitácoras. La clave API queda embebida en el binario: si cambia, recompila y vuelve a grabar. Valida la URL final para no duplicar el prefijo `/api`.
6. **Construye antes de grabar:** carga la versión de ESP-IDF fijada por el equipo, usa el target correcto (`esp32` WROOM, `esp32c3` C3, `esp32c5` gateway), revisa opciones en `menuconfig`, compila y conserva log/hash. Nunca reutilices `build` o `sdkconfig` entre targets ni uses un perfil de prueba de 30 s como configuración de campo.
7. **Acepta la unidad solo con evidencia por etapa:** manifiesto válido en C5; nodo vinculado; comando despachado y ACK de aplicación; medición local con unidad correcta; respuesta API íntegra por ítem; registro central; lectura visible en web. Guarda captura/log sanitizados de cada comprobación.

La imagen de radio sin sensores del 7 de diciembre usó intervalo de 30 s y desactivó deep sleep; confirmó recepción de tramas no vinculadas, no lecturas ADS. La imagen ADS/SEN0193 se documenta por separado arriba. Ninguna de las dos pruebas confirma API, órdenes aplicadas ni autonomía.

## 6. Ajustes de cadencia según batería en el C5

En el firmware reciente del gateway, la página local contiene la sección **Conexión → Intervalos según batería**. Permite configurar los tres cortes que forman cuatro rangos de batería y el intervalo de cada rango. Los intervalos se validan entre 30 s y 24 h y deben aumentar —o quedarse iguales— conforme baja la batería. Conserva la configuración aprobada del equipo antes de cambiarla.

Valores compilados de referencia:

| Batería estimada | Intervalo predeterminado del firmware |
|---|---:|
| Mayor que 50 % | 10 min |
| Mayor que 25 % y hasta 50 % | 20 min |
| Mayor que 10 % y hasta 25 % | 40 min |
| 10 % o menos | 60 min |

Los ajustes hechos en la página se aplican en RAM y se pierden al reiniciar; tras el arranque se usan otra vez los valores compilados. En la prueba rápida del primer equipo, el intervalo explícito de 30 s del servidor no se alarga por la política de batería. Por lo tanto, una lectura de laboratorio no debe extrapolarse a autonomía de campo. Este control aún debe verificarse en la placa física. El manifiesto central también fija una cadencia para el nodo: las reglas de firmware, manifiesto y API deben quedar alineadas antes de medir autonomía.

## 7. Estados administrativos en la plataforma

La web permite marcar nodos y sensores **Operativo**, **Inactivo** o **En mantenimiento**. No confundas ese estado con el estado observado de comunicación: **Sin respuesta reciente/Fallando** y **Sin inicializar** son proyecciones automáticas.

- **Operativo:** entra en el flujo regular si la identidad, asignación, radio y manifiesto están correctos.
- **Inactivo:** el firmware descrito omite medición ambiental y conserva reportes de gestión/batería. No significa que el circuito haya perdido alimentación.
- **En mantenimiento:** se pueden conservar muestras de diagnóstico en el panel local; no son lecturas normales publicadas ni entran al promedio central.

El cambio puede esperar a la siguiente sincronización y al próximo despertar del nodo. El gateway no despierta por radio un nodo en deep sleep. Para excluir un sensor, cambia el estado administrativo con mapping revisado; retirar físicamente el componente exige actualizar el inventario. Para olvidarlo sin conservar trazabilidad no uses eliminar: prefiere el estado Retirado disponible para sensores.

## 8. Gateway C5 y LED programable

La placa reportada integra una WS2812B direccionable (LED2, GPIO27). Está separada del LED rojo de alimentación/carga. Los colores siguientes son los patrones en código; falta validarlos visualmente en el gateway físico.

| Patrón | Lectura operativa |
|---|---|
| Azul: pulso cada 2 s | Arranque. |
| Ámbar: doble destello | Intento de conexión al router. |
| Rojo: doble destello | No está conectado al router; el AP local puede continuar activo. |
| Amarillo/ámbar: pulso cada 2 s | Router conectado, esperando respuesta del API. |
| Morado fijo | Servicio local sin router o API central desactivado. |
| Verde fijo | Hubo HTTP 2xx en los últimos cinco minutos; confirma cada lectura por separado. |
| Naranja: triple destello | El servidor respondió HTTP no exitoso (por ejemplo, autenticación/configuración). |
| Magenta: doble destello | Falló la petición o el API respondió 5xx. |
| Cian: destello de 180 ms | Entró una trama ESP-NOW a la recepción; aún puede fallar validación/procesamiento. |
| Azul claro: destello de 180 ms | Se inició una petición HTTP; no indica el resultado. |

Los destellos de radio/HTTP sustituyen el patrón de estado brevemente. No conectes resistencias ni accesorios a GPIO27: también interviene en el arranque del C5. No confundas el LED rojo físico con los patrones del firmware.

## 9. Cambio de batería y manipulación de cableado

### Sustitución de pila y reinicio

Usa el [procedimiento seguro de sustitución de pila y reinicio](procedimiento-sustitucion-pila-y-reinicio.md). No retires el portapilas bajo carga; aísla USB y otras fuentes y verifica el riel sin tensión. La química, switch y ruta USB+batería deben confirmarse en la unidad antes de ejecutar. El estado web INACTIVO no es apagado físico.

### SEN0193 y cable CAT5

Las sondas salen del case por un cable Ethernet CAT5 que en este montaje no debe tratarse como cable apto para exterior ni para movimiento repetido. Evita jalones, torsiones, dobleces fuertes, pisadas y movimientos de la caja que tensionen sus salidas. Sujeta el cable para que no tire del sensor. Si se debe mover una sonda, hacerlo con autorización, equipo en OFF y el cable sostenido cerca de la caja; documenta el lugar y el mapping antes y después.

La convención observada es rojo para VCC/alimentación, negro para GND, y blanco puede ser GND en el tramo del portapilas señalado. Los cables de señal pueden tener otros colores: usa el esquema y etiquetas de la placa/sensor. Nunca conectes basándote solo en que un color “normalmente” es VCC.

## 10. Diagnóstico rápido

| Síntoma | Comprobaciones no destructivas |
|---|---|
| Nodo sin reporte | Confirma última hora, alimentación/switch, identidad, sensor/estado administrativo, MAC vinculada, manifiesto y que ESP-NOW esté habilitado en ambos extremos. No confundas “aún no reporta en este arranque” con placa dañada. |
| Gateway sin API | Revisa Wi-Fi/URL base/ID/clave de forma local; compara reloj TLS, estado HTTP y log. Morado puede significar solo local; naranja y magenta indican clases distintas de respuesta. |
| Trama local pero no hay lectura web | Revisa manifiesto válido, revisión/mapping de slot, estado sensor y respuesta JSON por ítem; una recepción cian no demuestra persistencia. |
| Lectura de suelo extraña | Compara canal ADS1115 y mV, conexión, alimentación, calibración seca/húmeda y el sustrato. No cambies un umbral basándote en un valor porcentual aislado. |
| Batería muestra `?`/sin lectura | Revisa cableado del divisor y ADC con equipo apagado para inspección física; luego mide contra multímetro y configura química/rango correcto. No atribuyas porcentaje válido a una batería distinta. |

## 11. Pendiente de instalación y liberación

La instalación en el invernadero sigue pendiente. Antes de escribir un procedimiento ejecutable, documenta sitio y orientación, soportes, protección frente a humedad/condensación, ruta y alivio de tensión del CAT5, ubicación/profundidad de sondas, alimentación, cobertura ESP-NOW y recuperación de red. La caja y los cables descritos no han recibido una validación de intemperie en esta guía.

Antes de una liberación de firmware, archiva: commit, configuración sanitizada, versión ESP-IDF, target/chip, hash de binario, IDs/MAC bajo control de acceso, mapping de sensores, resultados de compilación, logs, lectura comparada con instrumento, respuesta API por lectura y verificación en la web. Una prueba host o una compilación no equivalen a una prueba física.

## Referencias del repositorio

- [Mapa del firmware](../arquitectura/00-mapa-del-repositorio.md)
- [Estado candidato](../../firmware/STATUS_CANDIDATO.md)
- [Interfaz local del gateway](../../firmware/gateway/src/red/servidor_web/README.md)
- [Identidad y perfiles](../arquitectura/04-identidad-enrolamiento-perfiles.md)
- [Referencias API](../referencias/apis.md)



