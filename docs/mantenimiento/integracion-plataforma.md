# Integración con la plataforma web

Qué intercambia el gateway con la API de CimaInvernadero. El contrato completo está en `CimaInvernadero/docs/API_GATEWAY_V1.md`; el lado web, en `CimaInvernadero/docs/mantenimiento/integracion-gateway.md`.

> **En cambio (17-dic-2026):** la identificación de placas pasó a hacerse por MAC (commit local en `test`, sin compilar ni grabar en placas). El gateway resuelve cada trama por la MAC de origen y anuncia toda placa cuya MAC no esté vinculada; en la web se acepta o se rechaza en Detectados. La ruta heredada aún conserva MAC compiladas para los IDs 2 y 4. Esta parte puede seguir cambiando.

## Quién decide qué

| Dato | Lo decide | Llega al equipo por |
|---|---|---|
| Qué nodos atiende el gateway | La web (vínculo) | Manifiesto |
| Qué sensores tiene cada nodo y su `sensor_id` SQL | La web (ficha del nodo) | Manifiesto |
| Intervalo base, estado y tipo de alimentación del nodo | La web (ficha del nodo) | Manifiesto → gateway → nodo |
| Sensores compilados y pines | Firmware (menuconfig) | Build |
| `firmware_node_id` del nodo | La web, a partir de la MAC vinculada | Manifiesto → gateway → nodo → NVS |
| Wi-Fi y URL de la API del gateway | Página local o build | NVS del gateway |
| ID y clave del gateway | Registro en la web | Build del gateway |

Si los sensores compilados y los asignados en la web no coinciden, el gateway no puede traducir la lectura y la API la rechaza.

## Identidades

- MAC STA del nodo: identifica a la placa. Se ve en el monitor serie, en la página local o en "Detectados". Si se cambia la placa, cambia la MAC y basta registrar la nueva en la web. No autentica: ESP-NOW va sin cifrado.
- `firmware_node_id`: número de la placa, distinto de la MAC y del ID SQL. Con `TECLA_NODE_ID_FROM_GATEWAY` (activo por defecto), una placa sin ID arranca con uno provisional tomado de su MAC; el gateway le responde con el ID que la web asignó a esa MAC, el nodo lo guarda en NVS y reinicia. La consola (`identity provision <id>`) queda como alternativa manual.
- `gateway_id` y clave: los da la web al registrar el gateway. La clave se muestra una sola vez.
- `sensor_firmware_id`: nombre del sensor dentro de la placa (`dht22-1`, `veml7700-1`, `sen0193-1` … `sen0193-4`). Debe escribirse igual en la web; ver la sección siguiente.
- Los IDs de `tipo_dato` de la base (temperatura, humedad, luz, humedad del sustrato) están compilados en el gateway; si cambian en la base, hay que recompilar.

## ID de firmware de los sensores

Cada sensor registrado en la web (Nodos → Editar → Dispositivos y actuadores → **ID en el firmware**) debe tener exactamente uno de estos identificadores. La tabla está fija en el gateway (`firmware/gateway/src/telemetria/puente_telemetria.c`, comparación exacta con `strcmp`, distingue mayúsculas):

| ID en el firmware | Sensor | Cuándo existe en el nodo |
|---|---|---|
| `dht22-1` | DHT22 (temperatura y humedad del aire) | DHT22 activado en `menuconfig` |
| `veml7700-1` | VEML7700 (luz) | VEML7700 activado en `menuconfig` |
| `sen0193-1` … `sen0193-4` | SEN0193 en los canales A0 … A3 del ADS1115 | ADS1115 y cada canal activados en `menuconfig` |

- Solo se puede usar un ID que el nodo realmente reporte según lo activado en `menuconfig`.
- Es único **dentro de cada nodo**: varios nodos pueden tener `dht22-1`. El nombre para mostrar del sensor es libre.
- El nodo se identifica por su MAC; no hay un número de nodo en `menuconfig` que deba coincidir.
- Si el ID no coincide (por ejemplo `dht-4`, `DHT22-1` o `sen-8`), las lecturas llegan al gateway pero **se descartan** sin publicarse. La web antes no avisaba; revisar este dato primero cuando un sensor no muestra datos y el nodo sí se comunica.
- Si se agrega un tipo de sensor nuevo al firmware, hay que agregar su ID a esa tabla del gateway y documentarlo aquí y en la web.

## Llamadas del gateway a la API

| Ruta | Para qué |
|---|---|
| `GET /api/gateway/v1/manifest` | Descargar nodos, sensores e intervalos. |
| `POST /api/gateway/v1/manifest/ack` | Confirmar el hash aplicado. La web lo muestra como "Recibido por el gateway". |
| `POST /api/gateway/v1/heartbeat` | Presencia del gateway y, por nodo, batería, modo y hashes aplicados. |
| `POST /api/lecturas` | Subir cada muestra. Lleva `firmware_node_id`, `boot_id`, `seq`, hora y hashes del manifiesto. |
| `POST /api/gateway/v1/discovery/candidates` | Avisar de placas oídas que no están vinculadas. |
| `/api/gateway/v1/commands/...` | Cola de órdenes, cada 15 s (preparada para actuadores, sin uso físico aún). |

Todas llevan `X-Gateway-Id` y `X-Gateway-Key`. Si la API responde 401, la clave o el ID compilados no corresponden al gateway registrado.

## Dar de alta un nodo nuevo (resumen)

Paso a paso detallado en [procedimientos.md](procedimientos.md).

1. Compilar el nodo con sus sensores y con la comunicación ESP-NOW encendida, y anotar su MAC.
2. Encenderlo cerca del gateway: aparecerá en "Detectados" de la web.
3. En la web: aceptar la placa en Detectados y vincularla (por MAC) a la ficha del nodo, o usar "Reemplazar placa" si sustituye a otra, y asignar sus sensores.
4. Esperar a que el gateway descargue el manifiesto; el nodo recibe su ID, lo guarda y reinicia. Confirmar en la página local que reporta.
5. Comprobar en la web que llegan lecturas, no solo que el gateway lo ve.

## Fallas frecuentes

| Síntoma | Causa probable | Qué revisar |
|---|---|---|
| Un sensor no muestra datos pero el nodo sí se comunica | El ID en el firmware no coincide con la tabla (por ejemplo `dht-4`). Las lecturas se descartan. | Ficha del nodo en la web; sección "ID de firmware de los sensores". |
| El nodo no aparece en la página local | ESP-NOW apagado en el nodo o el gateway, o MAC del gateway mal escrita en el nodo. | Monitor serie del nodo. |
| Aparece en "Detectados" pero no envía datos | Su MAC no está vinculada en la web, o el gateway aún no descarga el manifiesto nuevo. | Configuración → Gateways en la web. |
| El nodo reinicia una vez tras vincularlo | Normal: adoptó el ID que le entregó el gateway. | Monitor serie. |
| El gateway ve lecturas pero la web no | Sin Wi-Fi, URL mal escrita, clave inválida, sensor sin mapear o hash viejo. | LED, pestaña Conexión de la página local, registros de Railway. |
| Faltan lecturas justo tras un cambio en la web | El gateway descarta muestras con el manifiesto viejo hasta descargar el nuevo. | Normal; se corrige solo en el siguiente ciclo. |
| El intervalo no cambia | El nodo está dormido y lo recibe en su siguiente despertar; desde 600 s el gateway puede alargarlo por batería. | Página local, detalle por nodo. |
