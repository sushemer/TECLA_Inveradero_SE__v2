# Catálogo de builds locales

Inventario observado el 13-dic-2026. Los builds son artefactos locales, no fuentes versionadas. Los snapshots conservan su configuración original; no se asume que todos sean actuales ni seguros para flashear.

## Gateway C5

| Carpeta | Estado conocido |
|---|---|
| gateway/build/ | Build ESP-IDF de trabajo; inspeccionar target y configuración antes de reutilizar. |
| gateway/build-codex-config-ack-20261212/ | Snapshot de pruebas de ACK/configuración; histórico. |
| gateway/build-codex-gateway-mac/ | Snapshot histórico. |
| gateway/build-codex-gateway-recheck/ | Snapshot histórico de revisión. |
| gateway/build-codex-ui-20261208/ | Interfaz anterior; histórico. |
| gateway/build-codex-ui-single-countdown-20261211/ | Interfaz anterior; histórico. |
| gateway/build-codex-wifi-scan-20261212/ | Build de escaneo Wi-Fi anterior a la mejora final. |
| gateway/build-codex-wifi-ui-polish-20261212/ | App compilada y cargada por COM16 el 12-dic-2026; no confirma por sí sola que la página respondiera después del reinicio. |

Hay otro directorio de compilación en la raíz: build-codex-wifi-scan-20261212/. Está conservado en su lugar porque no se confirmó si su binario es distinto o se necesita para recuperar pruebas.

## Configuración local del nodo

| Ruta | Contenido y cuidado |
|---|---|
| nodo/config/ | Defaults candidatos y notas por perfil; no se aplican al build automáticamente. Confirmar ID, placa y cableado antes de seleccionar. |
| Variantes DESKTOP-BS27THB | Retiradas del checkout el 14-dic-2026 tras verificar copias SHA-256 idénticas en el respaldo externo local; nunca estuvieron en el build activo. Véase la [guía de respaldos](../docs/guia-respaldos.md). |
| nodo/b-n4m/ | Artefactos ESP-IDF locales; su perfil/configuración no está certificado como instalación final. |
## Nodos

| Carpeta | Estado conocido |
|---|---|
| nodo/build/ | Build ESP-IDF de trabajo; validar configuración antes de reutilizar. |
| nodo/build-awake-node1-20261208/ y build-awake-node4-20261208/ | Imágenes de pruebas despiertas; no son la configuración final de bajo consumo. |
| nodo/build-codex-node1/ | Snapshot del Nodo 1; comprobar ID/MAC/pines y fecha antes de usar. |
| nodo/build-codex-node4-dry-margin/ | Configuración previa no equivalente a la validación de circuito final; no tomar como final. |
| nodo/build-codex-node4-recheck/ | Descalificado en la revisión previa; no flashear sin reconstruir y verificar la configuración. |
| nodo/build-install-node1-20261208/, build-install-node2-20261208/ y build-install-node3-20261208/ | Presets históricos de preparación; verificar discrepancias físicas documentadas antes de usar. |
| nodo/build-nodo2/ y build-nodo4/ | Builds de trabajo antiguos; revisar configuración y contenido antes de usarlos. |

## Cómo hacer una compilación reproducible

- Generar un build nuevo con nombre fechado o usar el build/ de trabajo del proyecto; no sobrescribir un snapshot útil.
- Guardar el preset exacto junto a la evidencia de la compilación.
- Registrar el target ESP-IDF, ID técnico, MAC, pines, funciones activadas y SHA-256 del binario.
- Mantener separados build (compilación), backups (copias de seguridad) y Pruebas/Resultados (evidencia).
- Los directorios se conservan en sus rutas actuales porque el caché de CMake puede depender de rutas absolutas. No moverlos hasta tener una copia verificable y confirmar qué build usa cada perfil.

Este catálogo clasifica los artefactos conocidos; no sustituye la inspección del sdkconfig y el binario antes de grabar una placa.