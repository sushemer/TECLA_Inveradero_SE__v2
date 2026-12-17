# Índice de respaldos

Las carpetas de este índice son snapshots de recuperación. No son el código activo ni deben copiarse completas sobre el proyecto sin comparar los archivos.

| Ruta | Alcance |
|---|---|
| backups/ | Cambios transversales y documentos previos, agrupados por tarea/fecha. |
| firmware/gateway/backups/ | Fuentes y binarios previos del gateway C5. |
| firmware/nodo/backups/ | Presets, configuración y documentos previos de los nodos. |
| firmware/nodo/backups/sdkconfig-antiguos-2026-12-14/ | Cinco archivos sdkconfig*.old movidos fuera de la carpeta activa; son snapshots locales y no deben flashearse directamente. |
| Documents/CodexBuilds/Invernadero/Respaldo_organizacion_firmware_20261207/fuentes_locales_no_compiladas | Copia externa local verificada por SHA-256 de cuatro variantes DESKTOP-BS27THB; se eliminaron sus duplicados del checkout. |
| Pruebas/Resultados/respaldos/2026-12-13/ | Tres versiones previas del informe de modos del Nodo 4, con hashes; no son pruebas nuevas. |
| firmware/gateway/backups/network-ui-before-polish-20261212/ | Estado previo a la mejora del selector de redes, más la app previa del gateway. |
| backups/repo-organization-before-20261213/ | Copia de README, índice de documentación, guía de firmware y .gitignore antes de esta organización. |

## Restauración segura

1. Identificar el archivo exacto que se necesita recuperar.
2. Comparar fecha, hash y contenido con la versión activa.
3. Copiar solo ese archivo a un destino temporal y revisar el diff.
4. No restaurar un binario en una placa sin comprobar target, configuración, MAC, pines y fecha.

Los respaldos se conservan; esta guía no autoriza borrarlos ni usarlos como firmware final.