# Persistencia

NVS conserva la identidad técnica, el manifiesto validado y el estado de la última orden de configuración. El registro de órdenes tiene versión, CRC, `firmware_node_id`, revisión aplicada, último resultado aplicado/rechazado y orden pendiente; se actualiza solo durante cambios de configuración, nunca por muestra. No se debe guardar cada lectura en NVS por desgaste; para histórico pendiente se evaluará una cola en flash externa o almacenamiento del gateway.

## Identidad por MAC (17-dic-2026)

Con `CONFIG_TECLA_NODE_ID_FROM_GATEWAY=y` (por defecto), la plataforma vincula la placa por su MAC de radio (Wi‑Fi STA) y el ID técnico lo asigna Monitorin:

- Sin ID en NVS, el nodo arranca con un ID provisional tomado de los últimos 4 bytes de su MAC (`tecla_node_identity_from_mac`).
- El gateway busca la MAC en su manifiesto y responde con el ID vinculado. Si es distinto, el nodo lo guarda en NVS (`tecla_node_identity_nvs_reprovision`) y reinicia para usarlo desde el arranque.
- Una placa nueva o de reemplazo no necesita la consola de provisionamiento: basta registrar su MAC en la plataforma.
- La MAC no autentica; ESP-NOW sigue sin cifrado en esta configuración.
