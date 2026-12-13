# Prueba de integración C5–nodo 4

Fecha: 8 de diciembre de 2026. Alcance: vínculo de radio, descarga del manifiesto y conectividad a la API.

## Resultado

La integración aún no está completa. La asignación del nodo 4 en la API es correcta, pero el C5 no está conectado al router y su copia local del registro está inválida y vacía. Sin manifiesto no autoriza el ID 4, no le entrega configuración y no puede validar órdenes ni lecturas productivas.

## Evidencia comprobada

- El nodo 4 por COM4 reportó ID técnico 4 y MAC STA `E0:8C:FE:5D:04:EC`.
- `GET /api/gateway/v1/manifest`, autenticado con la configuración local del C5, respondió HTTP 200. Incluyó dos nodos y el vínculo SQL 4 ↔ firmware 4 ↔ MAC `E0:8C:FE:5D:04:EC`; intervalo de prueba 30 s. El estado `CURRENT` del manifiesto viene de metadatos de presencia guardados en la API y no demuestra que el C5 lo tenga aplicado ahora.
- La página local del C5 respondió antes del cambio: SSID guardado `Samsung Galaxy S7 9747`, contraseña configurada, API configurada, `sta_connected=false`; el registro local indicó `registro local inválido; revisión necesaria` y cero nodos.
- Se guardó de nuevo el SSID y la contraseña ya proporcionados, con la URL de API existente. El gateway aceptó HTTP 202 y reinició. El arranque confirmó timeout de asociación STA y reintento de Wi‑Fi cada 60 s.
- El escaneo desde Windows no encontró el hotspot `Samsung Galaxy S7 9747`; sí encontró la red local `TECLA-Gateway`. Después del flasheo, la página local volvió a responder y confirmó `sta_connected=false`, `api_configured=true`, registro inválido y cero nodos.

## Cambio instalado en el C5

Los anuncios de capacidades de un nodo sin vínculo se deduplican por ID técnico y MAC mientras el candidato está pendiente. Esto evita que anuncios repetidos llenen la cola de ocho espacios durante una pérdida de Wi‑Fi. El candidato se libera al enviarlo, recibir rechazo definitivo o descartarlo por falta de espacio; los reintentos conservan su reserva.

- Build ESP-IDF 5.5.2 para ESP32-C5: correcto.
- Binario: `C:\Users\SUSHEMER\Documents\CodexBuilds\Invernadero\c5-candidate-dedupe-20261208\build\tecla_gateway.bin`.
- SHA-256: `8C2ED6E96E8B7A7357954C068090F1C465AFC77ECD93EBC14ABDD0260E5ADDFC`.
- Flasheado por COM16; verificación esptool correcta. Se escribieron bootloader, aplicación y tabla de particiones; no se ejecutó borrado completo y no se tocó la partición NVS.
- La aplicación local del gateway arrancó y la API local volvió a responder después del flasheo.

## Pendiente para cerrar la prueba

1. Mantener el hotspot `Samsung Galaxy S7 9747` visible en 2.4 GHz. El C5 ya tiene guardadas las credenciales indicadas.
2. Confirmar en `http://192.168.4.1/api/config/network` que `sta_connected=true`.
3. Confirmar en `http://192.168.4.1/api/nodes` que el registro deje de ser inválido y contenga los nodos del manifiesto.
4. Esperar el anuncio/heartbeat del nodo 4; verificar que desaparezca “no autorizado”, reciba configuración del gateway y reporte confirmación.
5. Validar mediciones de los sensores y su llegada a la API. No se cambió el estado del nodo ni su intervalo de 30 s.

No se confirmó en esta sesión una lectura productiva nueva ni la recepción de órdenes de modo. El bloqueo actual es la asociación Wi‑Fi del C5 al hotspot; el manifiesto de la API y la identidad del nodo 4 sí coinciden.