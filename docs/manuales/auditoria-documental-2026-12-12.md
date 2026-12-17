# Auditoría documental y de evidencia

**Fecha de corte original:** 12 de diciembre de 2026  
**Repositorio examinado:** TECLA_Inveradero_SE__v2, rama local test

## Alcance y preservación del trabajo

Antes de redactar se revisaron el estado Git, README e índices, estructura de docs y firmware, manuales existentes, configuración/CMake, fuentes de protocolo, pruebas/resultados, archivos de circuito e inventario de imágenes. No se encontró AGENTS.md rastreable. El checkout tenía modificaciones locales numerosas y no publicadas: README, arquitectura, protocolo, firmware, borrados de rutas anteriores, nuevos módulos y archivos sin seguimiento. Se conservaron esos cambios y no se tocó firmware, web ni API.

Antes de modificar los índices se respaldaron docs-README.md y manuales-README.md en backups/manual-evaluacion-pre-20261212/. El [manual de evaluación](manual-evaluacion-sistema.md), la [guía de usuario web](guia-usuario-plataforma.md) y el [procedimiento seguro de pila/reinicio](procedimiento-sustitucion-pila-y-reinicio.md) y este informe son archivos nuevos; no se reemplazaron las guías técnicas existentes.

## Evidencia cronológica

| Fecha | Fuente | Evidencia | Alcance/límite |
|---|---|---|---|
| 07-dic-2026 | Pruebas/Resultados/Nodo4_C5_radio_2026-12-07.md | Nodo 4 WROOM transmitió avisos; C5 los vio como candidato no vinculado. | Sin manifest válido, sensores, órdenes, HTTP/API/BD/web. |
| 07-dic-2026 | Pruebas/Resultados/Nodo4_SEN0193_2026-12-07.md | ADS1115 0x48, SDA32/SCL33; mV observados por cuatro canales; A3 ≈0.19 % fue el único preparado para radio; batería ≈454 mV sin porcentaje. | Imagen distinta a ensayo radio; no API/web ni calibración de riego. DHT/VEML desactivados. |
| 08-dic-2026 | Pruebas/Resultados/integracion-c5-nodo4-2026-12-08.md | GET manifest devolvió asignación API; C5 no conectó al router y su registro local quedó inválido/vacío. | No prueba aplicación del manifest al equipo ni lectura persistida. |
| 11-dic-2026 | Pruebas/Resultados/Nodo4_C5_API_2026-12-11.md | Once lecturas consecutivas de A0 a 30–31 s fueron persistidas por Railway; cola 0/64, sin descartes durante observación. | Imagen despierta, solo A0 productivo; batería inválida; canales restantes, órdenes y sueño limitados. El dashboard no se revalidó visualmente. |
| 12-dic-2026 | firmware/nodo/src/sensors/MEASUREMENT_POLICY.md y firmware/STATUS_CANDIDATO.md | El preset fuente universal A0–A3 contiene referencias 2596/925 mV y validación de presencia; el usuario relató que durante el ensayo solo había un pull-down de 47 kΩ en A1. No hay mapa final de resistores. | No demuestra cuatro sondas equivalentes, un juego final de resistores ni presencia correcta. A2 necesita medición controlada con circuito final. |

Los resultados host descritos por el firmware son ensayos de lógica, no evidencia física.

## Contradicciones y reconciliación editorial

1. **API sin prueba versus persistencia comprobada.** Guías y reportes del 7–8 dic dicen que API/web no se había verificado. El informe posterior del 11-dic registra persistencia física de A0 en Railway. El estado actual se expresa limitado a A0 y esa corrida; no incluye dashboard autenticado.
2. **Intervalos y configuración.** Revisión local posterior del checkout hermano `CimaInvernadero` (12-dic) muestra el intervalo como parte del manifiesto en el campo “Lectura ambiental cada (segundos)” de Nodos vinculados. El código admite el intervalo dentro del snapshot; guardar en web solo actualiza estado deseado. No se verificó en placa que gateway/nodo lo hayan aplicado, ni que la versión local esté desplegada. El informe del 11-dic prueba 30 s en otra imagen/corrida, no todas las cadencias ni este ciclo de confirmación.
3. **Cliente HTTP v3 versus contrato web.** El contrato publicado dice que el cliente central v3 del gateway es experimental/desactivado y que la aplicación activa no consume todo el contrato. El estado firmware posterior describe lecturas físicas enviadas, mientras el contrato público actual indica que algunas rutas v3/órdenes no se consumen o están deshabilitadas. Sin hash/commit de firmware de la corrida alineado con despliegue, se afirma solo la persistencia A0 observada, no el contrato entero ni comandos.
4. **Mapping de sensor.** En la revisión local más reciente, la pantalla envía `sensor_id`, `sensor_firmware_id` y `canal`; el contrato conserva los tres. Esto resuelve la omisión de canal documentada en la revisión anterior del frontend. Aún no demuestra que canal configurado corresponda al cableado físico ni que todos los canales funcionen.
5. **Tres corridas del Nodo 4.** El 7-dic radio sin sensor y ADS/SEN0193 fueron imágenes separadas; la primera solo demuestra recepción de candidato. El 11-dic es otra corrida posterior. No se fusionan ni se presume qué imagen quedó instalada después.
6. **Perfil versus cableado.** Kconfig/pinouts describen perfiles configurables, no continuidad del montaje. Las lecturas ADS son evidencia del bus/ADC durante el ensayo. El 12-dic el usuario relató un pull-down de 47 kΩ solo en A1 durante una disposición exploratoria; no existe mapa final de resistores A0–A3.
7. **Porcentaje SEN0193.** Referencias y canales varían entre corridas. Se conserva el dato del 11-dic: A0 descrito seco subió de 0 a ≈4.29 %. No se declara calibración ni control de riego. A3 del 7-dic pertenece a otra imagen.
8. **Divisor de batería.** R1=220 kΩ/R2=100 kΩ y límites de voltaje son defaults/referencias. Esquemas no prueban componentes ni química instalados; 454 mV con porcentaje nulo no equivale a 0 %.
9. **Web/UI (revisado al 14-dic).** En el checkout local hermano `CimaInvernadero`, rama `test`, la vista Gateway muestra `Estado del nodo` y etiquetas separadas para acuse del gateway y hashes reportados por el nodo. La inspección del endpoint/listado y componente indica que `Estado del nodo` es el estado de la ficha SQL; el listado no devuelve `effective_mode` y la vista no presenta un último modo confirmado separado. El 13-dic se observó en Monitorin el acuse de gateway y las revisiones actuales del nodo, pero el C5 informó cero reportes en un arranque posterior. No se inició sesión autenticada ni se inspeccionó despliegue vivo.
10. **Circuito/fotos.** Circuito/ contiene diseños Proteus/SPICE; diagramas y composición de alimentación son referencias. Fotos de Talleres son históricas y no identifican el montaje actual.
11. **Impresión 3D.** No se encontraron STL/3MF/STEP/SCAD, cotas, tolerancias, material, perfil slicer u orientación/soportes.
12. **Despliegue.** La rama local test tiene cambios sin publicar. El contrato publicado separa código local y despliegue. No se inspeccionó despliegue vivo en esta tarea; la afirmación sobre Railway se limita al informe fechado.
13. **Sustitución de batería.** Las guías previas indicaban OFF y cuidado del portapilas, pero no requerían expresamente aislar todas las fuentes y comprobar el riel sin tensión. Se añadió un procedimiento separado, condicionado a verificar switch/celda/ruta de alimentación; si no se confirman, indica detenerse. Las versiones anteriores están respaldadas.
14. **Confirmación de manifiesto, revisada al 14-dic.** Se contrastaron `CimaInvernadero/docs/API_GATEWAY_V1.md`, `backend/src/routes/gatewayCommands.js`, `frontend/src/components/Configuracion/GatewayAdmin.js` y sus pruebas con `TECLA_Inveradero_SE__v2/firmware/gateway/src/aplicacion/inicio_gateway.c` y `firmware/nodo/src/radio/node_wire_v3_espnow.c`. El backend registra recepción gateway después de `POST /manifest/ack`; GET 200 no la sustituye. El gateway guarda/activa el snapshot en NVS y envía el acuse; el nodo guarda y devuelve `MANIFEST_ACK`, y el heartbeat posterior lleva los hashes aplicados. El manifiesto no contiene actuadores. Estos estados tienen código local; la vista no muestra por separado el último `effective_mode` confirmado. No hubo despliegue ni verificación física de la cadena en esta actualización.
15. **Verificación local reportada.** El resumen del 12-dic comunica 22 pruebas API aprobadas, una integración omitida por requerir BD temporal, frontend con 16 suites/71 pruebas, build web temporal y build aislado del C5. El informe distinto del 13-dic registra 11/11 pruebas backend de ACK/hash, 1/1 integración API+MySQL en BD temporal, UI Gateway 16/16 y pruebas host PASS. El informe especifica que son resultados locales/simulados; no demuestran despliegue, radio, NVS físico o nodos. No se reejecutaron pruebas para esta actualización.


## Observaciones de cableado relatadas el 12-dic

El usuario describió mover solo OUT entre A0–A3 en distintos ciclos, VCC/GND comunes, un pull-down 47 kΩ en A1 y otro ADS sin alimentación con GND compartido. Se mencionaron valores de pantalla de ≈599–610 mV/83–88 %, ≈0.5 mV y después ≈4.0 V; además, lecturas de multímetro de 2.67 V en A0 y 1.21 V en A2 con sondas secas y, posteriormente, ≈4.83 V para una sonda verde colocada en A2. No quedó una hoja de corrida que conecte cada cifra con color/canal/placa/estado; por eso se transcriben como observación relatada, no como medición reproducible. La salida reportada de 4.83 V exige comprobar AOUT respecto a GND y VDD del ADS antes de conectar.

## Fuentes examinadas

- Estado Git, raíz, README.md, docs/README.md y docs/manuales/README.md.
- Manuales: administrador, inventario hardware, perfiles Nodo 1/3, Nodo 2, Nodo 4, gateway, alimentación/cableado, software/API, y las guías de usuario web y sustitución/reinicio agregadas en esta actualización.
- Arquitectura, protocolo y firmware/STATUS_CANDIDATO.md; README de nodo/gateway; CMake/Kconfig y código de sensor, ADC, ciclo, batería, sueño, colas/telemetría, gateway y protocolo v3.
- Resultados del 7, 8 y 11-dic; guías de medición/pruebas; archivos Circuito/ e imágenes bajo docs/.
- Contrato/guía y código local del checkout hermano CimaInvernadero (rama test) y firmware del checkout TECLA_Inveradero_SE__v2, examinados para el complemento de confirmación del 12-dic.
- Rutas contrastadas: `CimaInvernadero/docs/API_GATEWAY_V1.md`, `docs/manuales/plataforma-web-api.md`, `backend/src/routes/gatewayCommands.js`, `frontend/src/components/Configuracion/GatewayAdmin.js` y `GatewayAdmin.test.js`; `TECLA_Inveradero_SE__v2/firmware/gateway/src/aplicacion/inicio_gateway.c` y `firmware/nodo/src/radio/node_wire_v3_espnow.c`.

## Límites de la auditoría

Para el corte original del 12-dic no se conectó hardware, midió tensión/continuidad, verificó qué firmware seguía grabado, inició sesión autenticada, consultó BD en vivo ni confirmó hash del despliegue. No se corrigió firmware/web/API. El alcance documental posterior del 14-dic está descrito en el addendum siguiente. Véanse el [manual de evaluación](manual-evaluacion-sistema.md), la [guía web](guia-usuario-plataforma.md) y el [procedimiento de pila/reinicio](procedimiento-sustitucion-pila-y-reinicio.md).

## Addendum documental del 14-dic-2026

Este complemento actualiza el alcance, el inventario de pruebas y varias afirmaciones del cuerpo original. La fila UI del punto 9 y el complemento de confirmación del punto 14 reflejan el estado anterior de la vista. En la revisión posterior del checkout local, los textos actuales son `Sin confirmación del gateway`, `Gateway recibió la configuración vigente`, `Gateway tiene una configuración anterior`, `El nodo reporta las revisiones actuales`, `El nodo reporta revisiones anteriores` y `El nodo aún no reporta sus revisiones`. La vista muestra **Estado del nodo**, pero ese valor proviene del estado administrativo de la ficha SQL; el endpoint/listado inspeccionado no devuelve `effective_mode` ni la vista expone un último modo confirmado separado. Por ello, no afirmar que el usuario ve actualmente el último modo aplicado físicamente.

El informe nuevo [Nodo 4: modos y confirmaciones, 13-dic](../../Pruebas/Resultados/Nodo4_modos_y_confirmaciones_2026-12-13.md) añade observaciones de pantalla/panel separadas de la prueba de Railway del 11-dic: el panel C5 mostró A0 y A3 en una ventana, y Monitorin mostró acuse de gateway y hashes actuales a las 05:25:59. En una comprobación local posterior el C5 registró cero reportes de Nodo 4 durante ese arranque; no se obtuvo telemetría fresca tras el cambio de estado. Esto no acredita una cadena continua ni un modo físico reciente. La prueba del 11-dic sigue siendo evidencia independiente de 11 lecturas consecutivas de A0 persistidas en Railway.

La validación local reportada el 12-dic (22 pruebas API aprobadas, una integración omitida por requerir BD temporal; frontend 16 suites/71 pruebas, build web aislado y build C5 aislado) se mantiene como corrida reportada, sin artefactos/hash de logs en el repositorio. El informe del 13-dic tiene resultados propios: 11/11 backend, 1/1 API+MySQL en BD temporal, UI Gateway 16/16 y pruebas host PASS; son verificaciones lógicas locales/simuladas y no demuestran Railway, radio o persistencia en placas. La discrepancia antes anotada sobre `GatewayAdmin.test.js` se considera resuelta para el snapshot del informe 13-dic; el test actual usa los rótulos de estado vigentes. No se reejecutaron pruebas en esta actualización documental.

### Limpieza, archivos preservados y configuración vigente

- El README raíz ahora enlaza documentación, recursos visuales, pinouts SVG, manuales por nodo, resultados, estado/builds y respaldos. Los diagramas de pinout son referencias de firmware; no verifican el cableado instalado. Se reportó una revisión de 86 Markdown con cero enlaces locales rotos y corrección de dos rutas. `API_GATEWAY_V1` está en `origin/test`; el README del frontend, en `origin/main`.
- Cuatro fuentes DESKTOP-BS27THB no compiladas se retiraron del checkout tras cotejar sus SHA-256 con copias externas intactas. Cinco `sdkconfig*.old` se movieron fuera de la carpeta activa del nodo y sus hashes constan en el índice de [configuraciones archivadas](../../firmware/nodo/backups/sdkconfig-antiguos-2026-12-14/README.md). Los tres snapshots anteriores del informe de Nodo 4 ya fueron trasladados a [respaldos/2026-12-13](../../Pruebas/Resultados/respaldos/2026-12-13/README.md) con hashes; no están pendientes de traslado. Builds y demás respaldos se conservaron. Rutas y alcance en la [guía de respaldos](../../docs/guia-respaldos.md).
- La cadencia Kconfig inicial vigente es 30 s solo como respaldo cuando NVS no contiene una cadencia válida. Una orden válida del gateway queda persistida en NVS y se conserva sin comunicación; editar Kconfig no reemplaza el valor persistido. Los escalones 600/1200/2400/3600 s corresponden a política de batería del gateway, no al intervalo inicial de respaldo.
- El sueño es una opción separada de la cadencia. Los perfiles `sdkconfig.install-node1/2/3` tienen deep sleep activo y jitter 0; `sdkconfig.node4` es un perfil de prueba despierto. `firmware/nodo/config/nodo4-wroom-sen0193.defaults` es el preset candidato de instalación con deep sleep activo; el preset `...-test.defaults` mantiene el nodo despierto. Estas configuraciones no prueban qué binario se compiló, se flasheó o la autonomía real. Los archivos `.old` y presets respaldados son históricos, no selección vigente.

Esta auditoría conserva la distinción entre trabajo de documentación y evidencia de ejecución: el 14-dic no se compiló, flasheó ni probó producto. No se inspeccionó hardware en esta actualización ni se verificó despliegue público.




