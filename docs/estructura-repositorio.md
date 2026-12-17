# Estructura del repositorio

Guía para encontrar fuentes, documentación, pruebas, respaldos y builds locales sin confundirlos.

## Código fuente mantenido

| Ruta | Contenido y uso |
|---|---|
| firmware/nodo/ | Proyecto ESP-IDF de los nodos C3 y WROOM: aplicación, sensores, energía, configuración y pruebas del nodo. |
| firmware/gateway/ | Proyecto ESP-IDF del gateway C5: aplicación, ESP-NOW, cola, cliente de API, página local y configuración. |
| firmware/protocol/ y firmware/comun/ | Formatos de mensajes y módulos compartidos entre proyectos. |
| firmware/nodo/config/ | Presets candidatos y notas locales por nodo; revisarlos contra el cableado antes de compilar. |
| Variantes DESKTOP-BS27THB | Retiradas del checkout después de verificar copias exactas en un respaldo local externo; nunca fueron fuentes activas. |
| firmware/nodo/b-n4m/ | Salida ESP-IDF local con binarios/caché, no fuente mantenida. |
| Pruebas/ | Bancos de prueba separados y resultados físicos; no son firmware de instalación salvo que se indique expresamente. |
| Pruebas/Resultados/respaldos/ | Versiones previas de informes con hashes; no representan corridas adicionales. |
| Circuito/ | Acceso local al material de circuitos. Es un enlace del espacio de trabajo; no mover ni sustituir sin comprobar su destino. |
| docs/ | Arquitectura, manuales, referencias e índices. |
| backups/ y firmware/*/backups/ | Copias previas fechadas. Son recuperación, no fuentes activas. |

La plataforma web y la API se mantienen en el repositorio CimaInvernadero (https://github.com/ClubTECLA/CimaInvernadero), no aquí. work/ contiene archivos locales de apoyo y no se incorpora automáticamente a Git. Las fuentes locales retiradas están respaldadas fuera de este checkout; consulta docs/guia-respaldos.md.

## Builds ESP-IDF

Los directorios build/ y build-* son salidas de compilación locales. Pueden guardar binarios, sdkconfig generado y cachés CMake con rutas absolutas. Por eso se dejan en su ubicación actual y no se mezclan con los fuentes ni se renombran automáticamente.

- El catálogo y la advertencia de cada snapshot están en firmware/BUILD_CATALOG.md. Se incluyeron también los presets candidatos de firmware/nodo/config/ y el build local b-n4m/.
- El build de gateway firmware/gateway/build-codex-wifi-ui-polish-20261212/ produjo la aplicación de la interfaz de redes cargada en el C5 el 12-dic-2026.
- El build en la raíz build-codex-wifi-scan-20261212/ está fuera del proyecto ESP-IDF; se conserva hasta identificar si hace falta su artefacto.
- No elegir un build solo por su nombre. Antes de flashear, comprobar target, sdkconfig, identidad, pines, hash y fecha.
- No borrar builds ni respaldos como parte de una limpieza automática.

Los builds locales y binarios no se agregan al repositorio. Las reglas de .gitignore los ocultan del estado de Git, pero no los borran.

## Configuraciones y secretos

- sdkconfig.defaults y presets revisados son la base que se debe documentar.
- sdkconfig generado pertenece a cada computadora/build y no demuestra por sí solo lo que está cargado en una placa.
- Configuraciones locales y archivos de credenciales permanecen sin publicar. No usar git add . para incorporarlos sin revisar.
- Antes de un cambio de firmware, copiar los archivos que se van a editar en una carpeta fechada bajo backups/.

## Orden de trabajo recomendado

1. Leer el estado del firmware en firmware/STATUS_CANDIDATO.md y el README del proyecto correspondiente.
2. Seleccionar el proyecto y perfil; revisar físicamente pines y la identidad del equipo.
3. Configurar y compilar en un directorio de build identificado.
4. Registrar binario, hash, target, perfil y resultado.
5. Flashear solo después de verificar que el puerto y la placa corresponden.
6. Escribir el resultado fechado en Pruebas/Resultados/.

Esta organización evita mezclar el firmware de nodos, el gateway, los bancos de prueba y las imágenes históricas.