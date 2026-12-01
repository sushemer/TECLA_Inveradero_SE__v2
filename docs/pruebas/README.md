# Pruebas y metodología

## Dónde están

- firmware/protocol/v3/tests/: serialización, tamaños y validación de wire v3.
- firmware/gateway/tests/: cola, registro, manifiesto, diagnóstico y puentes del gateway.
- firmware/nodo/tests/: identidad, configuración y políticas del nodo.
- firmware/comun/operacion/: pruebas host de lógica compartida.
- Pruebas/: prototipos y ensayos de banco independientes; no se compilan automáticamente como parte del firmware.

## Cómo reportar evidencia

Separe siempre:

1. Implementado en código.
2. Ejecutado y aprobado en host.
3. Compilado con ESP-IDF para el target indicado.
4. Probado en la placa y circuito reales.
5. Documentado, pero aún no verificado.

Las pruebas host no reemplazan una compilación ESP-IDF, el enlace de radio, la comprobación de sensores ni la medición real de consumo. Consulte firmware/STATUS_CANDIDATO.md para resultados y bloqueos actuales.
