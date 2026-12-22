# Catálogo de compilaciones locales

Los directorios de compilación contienen rutas absolutas de CMake y se regeneran con ESP-IDF. El código, las configuraciones y los resultados de pruebas se conservan por separado.

## Compilaciones de trabajo

| Ruta | Uso |
|---|---|
| `firmware/nodo/build-nodo4/` | Ruta configurada en VS Code para el Nodo 4. Verifique el perfil `sdkconfig.node4` antes de compilar o flashear. |
| `firmware/gateway/build/` | Ruta de trabajo configurada en VS Code para el gateway. Verifique target y configuración antes de flashear. |

Los perfiles del nodo están en `firmware/nodo/config/` y los `sdkconfig.node*` locales. Los perfiles no certifican el cableado físico.

## Limpieza del 18 de diciembre de 2026

Se retiraron del árbol de trabajo los builds generados de `firmware/nodo/build-nodo1/`, `Pruebas/Prueba_2/Gate_Rojo/build/`, `Pruebas/Prueba_2/Nodo_Negro/build/`, `Pruebas/Prueba_3/build/` y `Pruebas/Prueba_ADS_SEN0193/build/`. Se archivaron localmente fuera del repositorio en `%USERPROFILE%\.codex\invernadero-builds-retirados-20261218\` para permitir recuperación.

Los builds de `Pruebas/Prueba_1/` (Gate, MAC y Nodo) siguen en su sitio porque el proveedor de archivos de OneDrive no permitió moverlos. Se pueden regenerar cuando el proveedor vuelva a estar disponible. No son necesarios para el firmware operativo.

Se conservaron los proyectos fuente de banco y los informes de `Pruebas/Resultados/` para reproducir y consultar ensayos anteriores.

## Compilación reproducible

- Seleccione el target ESP-IDF y el perfil correcto antes de compilar.
- Registre ID de placa, pines, configuración y SHA-256 del binario cuando se valide una imagen.
- Evite usar una imagen histórica como firmware final sin comprobar su configuración y evidencia.
- Mantenga los respaldos separados de los builds y de los informes de pruebas.
