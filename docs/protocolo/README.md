# Protocolo de comunicación

Esta carpeta describe los formatos entre nodo y gateway. Hay que distinguir el protocolo legacy v2 del wire v3:

- El formato v2 está en firmware/comun/protocolo/tecla_protocol.h.
- El codec y dispatch v3 están en firmware/protocol/v3/.
- La propuesta y compatibilidad se documentan en 03-protocolo-espnow.md.

La inclusión de fuentes en CMake o la aprobación de pruebas host no demuestra interoperabilidad en las placas. Revise [el estado del firmware](../../firmware/STATUS_CANDIDATO.md) antes de tratar una ruta como disponible.
