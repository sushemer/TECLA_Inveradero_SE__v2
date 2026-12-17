# Manuales del sistema

Las guías están separadas para que una persona que consulta no reciba instrucciones de administración y para que la administración del sitio no se mezcle con el mantenimiento del firmware.

Las referencias a GitHub bajo la rama `test` muestran la última versión publicada en esa rama y pueden no incluir cambios locales todavía sin publicar. Comprueba la fecha y el estado del repositorio de destino antes de tratar un enlace remoto como evidencia de que la página o prueba descrita está disponible.

## Elige tu recorrido

```mermaid
flowchart TD
  Q[¿Qué necesitas hacer?]
  Q --> A[Consultar datos del invernadero]
  Q --> B[Actualizar zonas o ubicación]
  Q --> C[Mantener placas, sensores, API o firmware]
  Q --> D[Identificar piezas y cableado]
  A --> AM[Guía de alumnado y consulta]
  B --> BM[Guía del encargado]
  C --> CM[Manual del administrador técnico]
  D --> DM[Inventario visual de hardware]
```

| Perfil | Guía | Alcance |
|---|---|---|
| Alumnado y consulta | En `CimaInvernadero/docs/manuales/alumnado-consulta.md` dentro del repositorio web | Inicio, plano, estado, lecturas e historial. |
| Encargado del invernadero | En `CimaInvernadero/docs/manuales/encargado-invernadero.md` dentro del repositorio web | Ubicación, imagen general/plano, límites de zonas, posición y estado administrativo de equipos, avisos opcionales. |
| Administrador técnico | [Manual técnico](administrador-tecnico.md) | Firmware ESP-IDF, identidad, sensor mapping, ESP-NOW, gateway C5, API, batería, cableado, diagnósticos y liberación. |

## Selecciona el pinout del nodo

- [Nodo 1 y Nodo 3 ESP32-C3](nodo1-y-3-c3.md): mismo perfil C3 con DHT22; documenta DATA GPIO4 y el divisor ADC opcional/por configuración.
- [Nodo 2 ESP32-C3](nodo2-c3.md): perfil C3 con DHT22, VEML7700 e I²C.
- [Nodo 4 ESP32-WROOM](nodo4-wroom.md): ADS1115, señales analógicas SEN0193 y batería.
- [Gateway ESP32-C5](gateway-c5.md): radio, Wi-Fi e indicador WS2812B.

## Inventario de equipo

- [Inventario de hardware y evidencia visual](inventario-hardware.md): gateway C5, perfiles Nodo 2/Nodo 4, sensores, ADC, alimentación, cableado, fotografías y pendientes de inspección del primer equipo.
- [Nodo 1 y Nodo 3 ESP32-C3](nodo1-y-3-c3.md): pinout compartido del perfil C3/DHT22 y diferencias entre firmware operativo y proyecto de banco.
- [Gateway C5](gateway-c5.md): función, red/radio, interfaz local, LED, enrolamiento y límites de las pruebas.
- [Nodo 2 ESP32-C3](nodo2-c3.md): perfil ambiental, DHT22, VEML7700, pines y medición de batería.
- [Nodo 4 ESP32-WROOM](nodo4-wroom.md): ADS1115, entradas SEN0193, pines, calibración y resultados de banco.
- [Alimentación y cableado](alimentacion-cableado.md): esquema de referencia, cambio de batería, colores y cuidado del CAT5.

## Lecturas complementarias

- [Guía del software embebido y la API](software-embebido-api.md): arranque, módulos, identidades, rutas HTTP, compilación y checklist de liberación.
- Hardware del primer equipo: `docs/manuales/hardware-primer-equipo.md` en el checkout de [CimaInvernadero](https://github.com/ClubTECLA/CimaInvernadero); el archivo local puede no estar publicado en la rama `test`.
- Guion sencillo del video: `docs/manuales/tutorial-video.md` en ese mismo checkout; el archivo local puede no estar publicado en la rama `test`.

La plataforma web/API está en [CimaInvernadero](https://github.com/ClubTECLA/CimaInvernadero); el firmware está en [TECLA_Inveradero_SE__v2](https://github.com/sushemer/TECLA_Inveradero_SE__v2). Un cambio de estado en la plataforma no apaga físicamente el nodo. La instalación de campo sigue pendiente de inspección y verificación.

## Manual integrado para evaluación

- [Manual de evaluación del sistema](manual-evaluacion-sistema.md): resumen ejecutivo, estados de evidencia, plataforma/API, firmware, ACK, cableado, pruebas reproducibles, límites y pendientes al 14-dic-2026.


- [Auditoría documental (12-dic-2026, addendum 14-dic)](auditoria-documental-2026-12-12.md): fuentes, cronología de pruebas, contradicciones, archivos respaldados y límites.


## Guías prácticas

- [Guía de usuario de la plataforma](guia-usuario-plataforma.md): consulta, estados, inventario y confirmación de cambios.
- [Procedimiento seguro de pila y reinicio](procedimiento-sustitucion-pila-y-reinicio.md): aislamiento, sustitución, arranque y riesgos de datos.

## Referencias de organización y evidencia

- [Estructura del repositorio](../estructura-repositorio.md): ubicación de firmware, aplicación, resultados y documentación.
- [Guía de respaldos](../guia-respaldos.md): inventario y alcance de los archivos preservados/archivados.
- [Catálogo de builds](../../firmware/BUILD_CATALOG.md): perfiles y artefactos de compilación, con límites sobre el flasheo.
- [Cronología de resultados del Nodo 4](../../Pruebas/Resultados/README.md), incluido el [informe de modos y confirmaciones del 13-dic](../../Pruebas/Resultados/Nodo4_modos_y_confirmaciones_2026-12-13.md).

