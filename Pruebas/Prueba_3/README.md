# Prueba 3: consumo y ciclo de nodos

Banco ESP-IDF aislado para caracterizar las placas de nodo. No modifica ni reemplaza `firmware/nodo` o `firmware/gateway`.

## Placa y perfil

El target ESP-IDF elige la familia de placa; en `menuconfig` se elige el nodo/perfil:

| Target | Perfil | Cargas que leerá el banco |
|---|---|---|
| `esp32c3` | Nodo 1 o 3 | DHT22; comparten el mismo montaje |
| `esp32c3` | Nodo 2 | DHT22 + VEML7700 |
| `esp32` | Nodo 4, DevKit/WROOM-32 | ADS1115 + cuatro canales SEN0193 |

Selecciona el perfil en `Prueba 3 > Placa y perfil físico`. En C3 sin VEML7700, elige ID 1 o 3. Nodo 2 fija ID 2; DevKit fija ID 4. El perfil 4 lee ADC crudo y mV, no porcentaje de humedad. El firmware activo de nodo 4 aún no integra el driver ADS1115; aquí se usa el driver aislado del banco.

## Modos

`Prueba 3 > Modo de prueba` ofrece modos excluyentes para que cada medición se interprete con claridad:

| Modo | Qué mantiene activo | Uso |
|---|---|---|
| CPU activa | Bucle de cálculo, sin radio ni lecturas por software | Estado CPU. Ventana por defecto 60 s; 0 = indefinida. Cede un tick cada segundo para que IDLE alimente el watchdog (99% de actividad con el tick configurado en esta PC). Sensores/ramas conectados pueden seguir consumiendo físicamente. |
| ESP-NOW TX | Broadcast periódico, Wi-Fi sin ahorro de radio | Medir ráfagas TX. El intervalo es configurable. El retorno exitoso de `esp_now_send()` indica aceptación local, no recepción ni ACK. |
| ESP-NOW RX | Radio escuchando continuamente | Medir escucha. Configura ventana finita o 0 para indefinida. Se cuentan tramas recibidas sin validar su contenido. |
| Deep sleep sostenido | Radio y CPU dormidos | Por defecto no configura despertar: permanece dormido hasta reset físico. El timer es opcional; al vencer, el chip reinicia y vuelve a entrar a sueño, por lo que habrá ráfagas periódicas de arranque. |
| Ciclo normal | Lectura del perfil y comunicación opcional | Lee sensores, puede enviar una trama y/o abrir ventana RX, apaga la radio y después espera o entra a deep sleep con timer. Tras TX conserva la radio activa por el margen configurable `Mantener radio activa después de transmitir` (100 ms iniciales). |

Durante deep sleep, ESP-NOW está apagado y no puede recibir comandos. En un ciclo con RX, el gateway/par de prueba debe escuchar en el mismo canal y coincidir con la ventana. Si se activa TX y RX, el orden configurable elige RX→TX o TX→RX. El paquete es solo de laboratorio; no implementa el protocolo del producto ni confirma ACK.

En ciclo normal, `Espera entre lecturas` es la espera **después** del trabajo. Si se habilita deep sleep, su duración también se cuenta después de lectura/comunicación. El periodo real entre muestras incluye arranque, sensores, radio y la espera/sueño; no equivale automáticamente al número de segundos configurado ni a los intervalos propuestos en la hoja.

El banco no corta la alimentación de DHT22, VEML7700, ADS1115 o SEN0193. Las rutinas activan lecturas disponibles; las cargas conectadas siguen en su rail entre lecturas. En particular, no supongas corriente cero de espera para SEN0193 si sigue conectado a 3,3 V. VEML7700 se apaga por registro tras leer. El ADS1115 hace conversiones single-shot a 128 SPS; no se convierte a humedad sin calibración.

En `Sensores que se leerán en ciclo normal` puedes desactivar la lectura individual de DHT22, VEML7700, ADS1115 o canales SEN0193 para medir una rutina concreta. **Eso no desconecta su VCC**. Los modos CPU/TX/RX/sueño solo cambian actividad de firmware/radio; cualquier sensor que siga conectado físicamente permanece en la medición total. Para corriente propia de una rama, mide esa rama en serie con el equipo apagado o desconéctala físicamente de forma segura.

## Pines configurables

`Prueba 3 > Pines` permite cambiar GPIO DHT22 y SDA/SCL I²C. Valores iniciales documentados:

| Señal | ESP32-C3 SuperMini | ESP32 DevKit/WROOM-32 |
|---|---:|---:|
| DHT22 datos | GPIO4 | GPIO4 |
| I²C SDA | GPIO5 | GPIO21 |
| I²C SCL | GPIO6 | GPIO22 |
| ADS1115 | Dirección `0x48`, A0–A3 | Dirección `0x48`, A0–A3 |
| VEML7700 | Dirección `0x10` | No forma parte del perfil 4 |

Son valores iniciales del repositorio, no confirmación del cableado de tu unidad. Contrasta placa, GPIO, dirección, VCC y GND con el montaje real antes de energizar. Evita GPIO reservados para flash, pines de arranque no deseados y pines solo de entrada donde se requiera salida.

## Configurar y compilar sin tocar `sdkconfig` del repositorio

En esta PC, el lanzador `export.ps1` está incompleto porque falta el archivo de constraints de Python. El script `usar_prueba.ps1` apunta al Python y herramientas ya instalados, omite solo esa comprobación de constraints, y conserva builds/configuraciones en `%TEMP%`, separados para C3 y DevKit. No instala paquetes ni flashea.

Desde PowerShell:

```powershell
$repo = 'C:\Users\SUSHEMER\OneDrive\Documentos\GitHub\TECLA\INVERNADERO\TECLA_Inveradero_SE__v2'
Set-Location "$repo\Pruebas\Prueba_3"

# Abrir menú para C3; elige perfil/nodo, modo, cargas y pines.
.\usar_prueba.ps1 -Target c3 -Accion menuconfig
# Compilar el C3 usando esa configuración.
.\usar_prueba.ps1 -Target c3 -Accion build

# Nodo 4: configura y compila en su entorno ESP32 independiente.
.\usar_prueba.ps1 -Target devkit -Accion menuconfig
.\usar_prueba.ps1 -Target devkit -Accion build
```

La primera ejecución crea `%TEMP%\tecla-prueba3-c3` o `%TEMP%\tecla-prueba3-devkit`, copia allí `sdkconfig` como punto de partida y genera el target correcto. En C3 fija la cabecera de flash a 4 MiB, coincidente con el chip detectado en el log de esta placa. Los siguientes usos conservan el `sdkconfig` temporal de ese target; C3 y DevKit no comparten opciones. Si el archivo existente indica otro target, el script se detiene para no reemplazarlo. El binario de C3 queda en `%TEMP%\tecla-prueba3-c3\build\pruebas_consumo_esp32.bin`; el de Nodo 4 en `%TEMP%\tecla-prueba3-devkit\build\pruebas_consumo_esp32.bin`.

No ejecutes `flash` hasta confirmar la placa, pines, sensores instalados y alimentación. Para leer logs sin alimentar por USB durante una prueba de corriente, usa UART con VBUS desconectado y tierra común, o desactiva `Imprimir resultados de sensores por UART`. Aun sin logs de sensores, la consola puede cambiar un poco la corriente; para medición estabilizada reduce la verbosidad de log tras comprobar la configuración.

## Configuraciones sugeridas para las cuatro filas de estado

Compila cada modo desde `menuconfig`; conserva el mismo target/perfil y cambia solo el modo:

| Fila a medir | Modo | Configuración clave |
|---|---|---|
| CPU activo | CPU activa | Radio y lecturas apagadas por el modo; ventana finita. |
| ESP-NOW TX | ESP-NOW TX | Canal común, intervalo TX registrado, ventana finita; compañero en RX. |
| ESP-NOW RX | ESP-NOW RX | Canal común, ventana finita; transmite un compañero. |
| Deep Sleep | Deep sleep sostenido | Timer desactivado para no repetir arranques; usa reset físico para despertar. |

Mide C3 y DevKit/WROOM por separado. Para nodo 1 y 3 elige el mismo perfil C3 sin luz y cambia ID. Nodo 2 requiere VEML7700. Nodo 4 elige target ESP32 y perfil ADS1115 + cuatro SEN0193. Si quieres revisar adquisición periódica, usa ciclo normal con intervalo breve y válido para el sensor; luego prueba comunicación con una sola dirección primero y TX+RX cuando el par esté sincronizado.

## Límites de interpretación

- El multímetro en serie mide corriente de su tramo. La lectura en la entrada del sistema incluye placa, reguladores, sensores y ramas conectadas; no atribuyas ese total a una sola carga.
- Un DMM común puede no capturar picos TX ni transitorios de arranque. Usa promedio documentado o instrumento con registro; no reportes el máximo de pantalla como pico real.
- El deep sleep del banco es un estado de chip real, pero el firmware de nodo activo todavía no implementa el ciclo periódico de batería/sueño.
- GPIO, rail y presencia física deben confirmarse antes de cada prueba. Este código no valida cableado ni protege frente a una conexión incorrecta.
