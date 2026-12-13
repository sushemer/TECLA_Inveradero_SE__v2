# Auditoría documental y de evidencia

**Fecha de corte:** 12 de diciembre de 2026  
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
9. **Web/UI.** En esta actualización se inspeccionó el checkout local hermano `CimaInvernadero`, rama `test`, con cambios no publicados: sesión administrativa común sin roles técnicos granulares, y vista Gateway con los estados “Pendiente de confirmación de recepción del gateway”, “Gateway recibió y guardó el cambio; falta confirmación del nodo” y “Configuración confirmada por el nodo”, además del último estado informado por nodo. No se inició sesión en un sitio desplegado. El 11-dic confirma persistencia API de A0, no dashboard ni este flujo nuevo.
10. **Circuito/fotos.** Circuito/ contiene diseños Proteus/SPICE; diagramas y composición de alimentación son referencias. Fotos de Talleres son históricas y no identifican el montaje actual.
11. **Impresión 3D.** No se encontraron STL/3MF/STEP/SCAD, cotas, tolerancias, material, perfil slicer u orientación/soportes.
12. **Despliegue.** La rama local test tiene cambios sin publicar. El contrato publicado separa código local y despliegue. No se inspeccionó despliegue vivo en esta tarea; la afirmación sobre Railway se limita al informe fechado.
13. **Sustitución de batería.** Las guías previas indicaban OFF y cuidado del portapilas, pero no requerían expresamente aislar todas las fuentes y comprobar el riel sin tensión. Se añadió un procedimiento separado, condicionado a verificar switch/celda/ruta de alimentación; si no se confirman, indica detenerse. Las versiones anteriores están respaldadas.
14. **Confirmación de manifiesto, complemento 12-dic.** Se contrastaron `CimaInvernadero/docs/API_GATEWAY_V1.md`, `backend/src/routes/gatewayCommands.js`, `frontend/src/components/Configuracion/GatewayAdmin.js` y sus guías con `TECLA_Inveradero_SE__v2/firmware/gateway/src/aplicacion/inicio_gateway.c` y `firmware/nodo/src/radio/node_wire_v3_espnow.c`. El backend solo registra recepción gateway después de `POST /manifest/ack`; GET 200 no la sustituye. El gateway guarda/activa el snapshot en NVS y envía el acuse; el nodo guarda y devuelve MANIFEST_ACK, y el heartbeat posterior lleva los hashes aplicados. Se documentan tres etapas UI y el estado confirmado separado del solicitado. El manifiesto no contiene actuadores. El código local cubre estas etapas, pero no hubo despliegue ni confirmación física. `GatewayAdmin.test.js` aún espera el rótulo anterior “Esperando confirmación del nodo”; requiere reconciliar el snapshot de test con el actual.
15. **Verificación local reportada, 12-dic.** Se comunicaron 22 pruebas API aprobadas, 1 prueba de integración con BD omitida por requerir BD temporal, frontend con 16 suites/71 pruebas aprobadas, build web exitoso en carpeta temporal aislada y compilación de C5 en build aislado. Sin flasheo ni prueba de cadena física/despliegue. No se encontró log/hash temporal en el repositorio; el conteo de frontend requiere identificar el snapshot, dado que el test local de `GatewayAdmin` espera un texto anterior. No se reportó build del firmware del nodo.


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

No se conectó hardware, midió tensión/continuidad, verificó qué firmware sigue grabado, inició sesión en aplicación, consultó BD en vivo, confirmó hash del despliegue ni ejecutó builds/tests. No se corrigió firmware/web/API. Véanse el [manual de evaluación](manual-evaluacion-sistema.md), la [guía web](guia-usuario-plataforma.md) y el [procedimiento de pila/reinicio](procedimiento-sustitucion-pila-y-reinicio.md).




