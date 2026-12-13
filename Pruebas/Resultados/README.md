# Resultados de pruebas

Cada archivo registra una corrida específica. No combines datos de imágenes, cableados o fechas distintas.

## Informes

- [Nodo 4 + C5: comunicación continua y API, 11 de diciembre de 2026](Nodo4_C5_API_2026-12-11.md): 11 reportes consecutivos a 30 s; A0 produjo porcentajes persistidos por la API; cola del gateway en cero. A1 se clasificó desconectado y A2/A3 inválidos; batería sin porcentaje. No declara calibración, modos físicos ni sueño finalizados.
- [Nodo 4 y C5: recepción ESP-NOW, 7 de diciembre de 2026](Nodo4_C5_radio_2026-12-07.md): el gateway recibió avisos de un nodo no vinculado; no prueba comandos ni API.
- [Nodo 4: ADS1115 y SEN0193, 7 de diciembre de 2026](Nodo4_SEN0193_2026-12-07.md): ensayo anterior y separado; sirve como histórico de mV/calibración provisional, no sustituye la prueba del 11-dic.
- [Integración C5 y Nodo 4, 8 de diciembre de 2026](integracion-c5-nodo4-2026-12-08.md): diagnóstico histórico previo a la recepción confirmada en API.

## Cómo leer los resultados

- **Host** valida lógica con datos de prueba; no representa el comportamiento de una placa.
- **Build** indica que una configuración compiló para un target.
- **Flasheo** indica qué partición se escribió y si se conservó NVS.
- **Recepción local** indica que el gateway vio o encoló una trama; no prueba aceptación por el servidor.
- **API/web** requiere registrar por separado la respuesta de cada lectura y su presencia en la base/página.

Los logs, hashes adicionales, identificadores y capturas que contengan datos de acceso deben guardarse en una ubicación privada de pruebas. No incluyas contraseñas, claves API ni identificadores de acceso en estos informes.
