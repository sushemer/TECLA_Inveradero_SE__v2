# Firmware del sistema de invernadero

El estado de los targets y sus límites está en [STATUS_CANDIDATO.md](STATUS_CANDIDATO.md). Esta carpeta contiene dos proyectos ESP-IDF (`nodo/`, `gateway/`) y componentes compartidos host-testables (`protocol/v3/`, `comun/operacion/`). Los prototipos en `Pruebas/` no forman parte de esos targets.

El nodo activo carga `firmware_node_id` provisionado desde NVS, separado del perfil de hardware, la MAC STA y los IDs SQL. La telemetría v2 del gateway usa la API legacy y conserva su ACK tras HTTP 2xx; el receptor v3 experimental está detrás de Kconfig y su ACK solo significa que el frame quedó en un buffer RAM local. No se debe interpretar como persistencia ni como entrega a la API.

No se han completado compilación ESP-IDF ni pruebas físicas. Mientras tanto, este software es un **candidato de firmware**. Las MAC reales se completan localmente al leer cada placa; los valores cero de los headers de ejemplo son marcadores.
