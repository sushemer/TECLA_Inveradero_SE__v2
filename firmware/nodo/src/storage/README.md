# Persistencia

NVS conserva la identidad técnica, el manifiesto validado y el estado de la última orden de configuración. El registro de órdenes tiene versión, CRC, `firmware_node_id`, revisión aplicada, último resultado aplicado/rechazado y orden pendiente; se actualiza solo durante cambios de configuración, nunca por muestra. No se debe guardar cada lectura en NVS por desgaste; para histórico pendiente se evaluará una cola en flash externa o almacenamiento del gateway.
