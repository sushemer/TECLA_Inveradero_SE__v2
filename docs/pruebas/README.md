# Pruebas y resultados del firmware

## Ubicación

- `Pruebas/Pasarela/`: pruebas host de la pasarela, organizadas por responsabilidad.
- `firmware/nodo/tests/`: pruebas host de lectura, identidad, configuración y políticas del nodo.
- `firmware/comun/operacion/`: lógica común host-testable.
- `firmware/protocol/v3/tests/`: codec, despacho y escenarios del protocolo.
- `Pruebas/Prueba_1` a los bancos bidireccionales: prototipos aislados; no se incorporan automáticamente al firmware operativo.
- `Pruebas/Resultados/`: evidencia física fechada y alcance de cada corrida.

Las pruebas unitarias permanecen junto al módulo que protegen. Este README es el índice de resultados y distingue host, build, placa y API/web.

## Resultado vigente — 11 de diciembre de 2026

El informe [Nodo 4 + C5: comunicación continua y API](../../Pruebas/Resultados/Nodo4_C5_API_2026-12-11.md) confirma 11 ciclos consecutivos de 30 s: ESP-NOW llegó al C5, el C5 mantuvo la cola en cero y el sensor SEN0193 A0 generó porcentajes guardados en la API. A1 apareció desconectado; A2/A3 quedaron inválidos; la batería marcó 454 mV sin porcentaje. La imagen de prueba mantuvo el nodo despierto.

La corrida todavía no cierra calibración física, detección concluyente en A2/A3, batería, órdenes de modo, sueño/despertar, operación offline del manifiesto, Nodo 3 ni presentación visual del dashboard oficial.

## Histórico

Los informes del 7 y 8 de diciembre describen pruebas anteriores y no se deben combinar con el montaje/imagen del 11 de diciembre. Consulta el [índice de resultados](../../Pruebas/Resultados/README.md).

## Criterio de reporte

Distingue siempre entre código implementado, test host, build ESP-IDF, resultado de placa y resultado API/web. El éxito de una capa no demuestra la siguiente. No marques un sensor como conectado solo porque aparece en las capacidades o el manifiesto.
