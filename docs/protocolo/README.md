# Protocolo de comunicación

Esta carpeta documenta los formatos de radio entre nodo y gateway. Para leer el resto del repositorio, usa “formato heredado” y “formato actual”; `v2` y `v3` son solo identificadores internos de las tramas:

- El formato v2 está en firmware/comun/protocolo/tecla_protocol.h.
- El codec y dispatch v3 están en firmware/protocol/v3/.
- La propuesta y compatibilidad se documentan en 03-protocolo-espnow.md.

La inclusión de fuentes en CMake o la aprobación de pruebas host no demuestra interoperabilidad en las placas. Revise [el estado del firmware](../../firmware/STATUS_CANDIDATO.md) antes de tratar una ruta como disponible.
