# Banco de consumo y ciclo de nodos

Esta es la Prueba 4 del plan. La carpeta conserva el nombre Prueba_3 porque el script, las configuraciones de banco y los documentos históricos dependen de esta ruta. Es un proyecto ESP-IDF separado; no compila el firmware operativo que está en firmware/nodo/ o firmware/gateway/.

## Placas y perfiles

| Target ESP-IDF | Perfil de banco | Uso |
|---|---|---|
| esp32c3 | Nodo 1 o 3 | DHT22 |
| esp32c3 | Nodo 2 | DHT22 y VEML7700 |
| esp32 | Nodo 4, WROOM/DevKit | ADS1115 y hasta cuatro entradas SEN0193 |

El target elige la familia de placa y menuconfig configura el perfil, sensores y pines. Confirme la configuración de cada build y el cableado antes de flashear. Los perfiles de banco no cambian automáticamente el firmware de producción.

## Modos de prueba

El menú permite CPU activa, ESP-NOW TX, ESP-NOW RX, deep sleep sostenido y ciclo normal. Los modos son excluyentes para poder medir cada rama. TX exitoso solo significa que ESP-IDF aceptó el envío; no prueba recepción. ESP-NOW no recibe durante deep sleep.

El lector ADS de este banco es diagnóstico: registra muestras por canal y no debe confundirse con la validación porcentual del firmware principal. Para los resultados del firmware operativo del nodo 4, consulte ../Resultados/Nodo4_SEN0193_2026-12-07.md.

## Configurar y compilar

El script usa ESP-IDF 5.5.2 ya instalado, mantiene builds separados en %TEMP% y no flashea:

~~~powershell
.\usar_prueba.ps1 -Target c3 -Accion menuconfig
.\usar_prueba.ps1 -Target c3 -Accion build

.\usar_prueba.ps1 -Target devkit -Accion menuconfig
.\usar_prueba.ps1 -Target devkit -Accion build
~~~

El binario se genera en la carpeta temporal indicada por el script. No ejecute flash desde este banco sin verificar placa, puerto, selección de sensores y alimentación. No use erase_flash para una prueba de aplicación.

## Resultados y límites

Esta carpeta caracteriza modos y consumo; no reemplaza la prueba del protocolo v3, la validación de estados administrativos ni el envío a la API. Registre el instrumento, alimentación, placa, configuración, duración y corriente mínima/promedio/máxima. El consumo total incluye la placa, reguladores, radio y sensores que sigan conectados.
