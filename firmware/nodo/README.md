# Firmware de nodos

Seleccione la placa (`esp32c3` o `esp32`) y use una carpeta de compilación distinta por configuración. Abra `idf.py menuconfig` desde el proyecto del nodo.

## Cadencia inicial y sueño

En menuconfig, la cadencia de respaldo inicial es 30 segundos para todos los targets. Solo se usa si NVS todavía no contiene una cadencia válida. Al recibir una orden válida del gateway, el nodo persiste y usa ese tiempo; si pierde comunicación, conserva el último valor guardado. Cambiar el default de Kconfig no borra ni reemplaza una cadencia ya guardada en NVS o en el sdkconfig del build.

El sueño es una opción separada. Los sdkconfig locales de instalación de los nodos C3 1–3 tienen deep sleep habilitado y jitter máximo de 0 s. El sdkconfig.node4 actual es un perfil de prueba despierto; el preset candidato config/nodo4-wroom-sen0193.defaults activa deep sleep y jitter 0. El perfil de prueba despierto no debe confundirse con el preset candidato de instalación. Estos valores describen configuración, no una prueba de autonomía ni validación física.

En “Sensores conectados y pines” active cada sensor y ajuste sus pines. El nodo muestra mV del ADS1115 en el monitor local, pero solo transmite al gateway un porcentaje estimado del SEN0193 cuando la calibración y validación eléctrica de ese canal están completas. El gateway no recibe mV como humedad.

En “Comunicación con el gateway” configure la MAC STA real del C5 y active ESP-NOW en ambos equipos. En “Medición del divisor de batería” ajuste ADC y resistencias según el cableado. El nodo promedia conversiones ADC en cada despertar y envía el voltaje medido en su HEARTBEAT; si queda fuera del rango esperado, conserva los mV y marca el porcentaje como desconocido. El gateway decide la cadencia y la envía en cada respuesta válida. El nodo guarda esa orden en NVS. Pinout acordado para C3: divisor de batería en GPIO0/ADC1_CH0 y DHT22 DATA en GPIO4; cuando hay VEML7700, SDA/SCL están en GPIO5/6 (dirección 0x10). Los perfiles de instalación 1–3 reflejan esta asignación; el VEML7700 está habilitado en el Nodo 2. El porcentaje depende de la batería y su calibración.

`TECLA_NODO_ID` solo queda para compatibilidad de tramas antiguas. No es el ID SQL, MAC ni `firmware_node_id`. La identidad técnica se guarda aparte en NVS mediante la consola serial opcional.

## Prueba local de sensores por USB

Para una prueba sin gateway, active `CONFIG_TECLA_NODE_IDENTITY_CONSOLE=y` y deje `CONFIG_TECLA_NODE_ESPNOW_ENABLE=n`. El sueño temporizado queda deshabilitado automáticamente al apagar la radio o activar la consola. Abra la consola serie configurada por ESP-IDF (configuración de proyecto: UART0/115200) y ejecute `identity provision <firmware_node_id_positivo>`. Después reinicie la placa: el programa leerá una vez los sensores seleccionados, mostrará resultados por UART y terminará. Este ID es técnico, no el ID SQL; use el definitivo si ya fue asignado. Si se provisionó un ID temporal, cambiarlo requiere `identity reprovision <nuevo_id>` y después `identity confirm-reprovision <nuevo_id>`.

La consola de provisioning existe, pero no se ejercitó en la prueba física reciente. La lectura ADS1115/SEN0193 sí se compiló y probó parcialmente en el nodo 4; consulte el resultado antes de reutilizar esa configuración. No extienda ese resultado a DHT22, VEML7700, batería ni a otras placas.

Hay una configuración de referencia para la prueba local del nodo 2 en `config/nodo2-c3-local.defaults`. Para prepararla en un directorio aislado (sin compilar todavía):

```powershell
$buildDir = "$env:USERPROFILE\Documents\CodexBuilds\Invernadero\nodo2-c3-local"
idf.py -B $buildDir -D "SDKCONFIG_DEFAULTS=config/nodo2-c3-local.defaults" set-target esp32c3
idf.py -B $buildDir menuconfig
```

En menuconfig confirme los sensores/GPIO y la opción de consola UART. La configuración activa del nodo no cambia hasta que se use ese directorio de build.

Perfil provisional actual del ADS/SEN0193 del Nodo 4: A0–A3 comparten la referencia de humedad de A0 (seco 2596 mV, mojado 925 mV), con los cuatro pull-down de 47 kΩ y la validación de presencia habilitados en configuración. Los cuatro pares siguen siendo editables individualmente desde menuconfig; compartir los valores ahora no impide calibrarlos por separado después. La configuración supone que hay físicamente una resistencia de 47 kΩ entre cada AIN y GND común; el firmware no puede comprobarlo. El usuario informó que actualmente no están instaladas, por lo que los estados de conexión no quedan validados físicamente hasta montarlas. La referencia 2596/925 mV es una referencia experimental común, no una calibración metrológica independiente de cada sonda.

```powershell
$buildDir = "$env:USERPROFILE\Documents\CodexBuilds\Invernadero\nodo4-wroom-sen0193"
idf.py -B $buildDir -D "SDKCONFIG=$buildDir\sdkconfig" -D "SDKCONFIG_DEFAULTS=config/nodo4-wroom-sen0193.defaults" set-target esp32
idf.py -B $buildDir -D "SDKCONFIG=$buildDir\sdkconfig" menuconfig
```

### Registro de la comprobación del 8-dic-2026

La página local del gateway mostró al Nodo 4 en ciclos de 30 s, con A0 y A3 como porcentajes bajos en estado Funcionando, A1 como Desconectado y A2 como Lectura inválida. Es evidencia de la interfaz del gateway, no calibración metrológica. En la API central el heartbeat más reciente sí actualizó batería a 100 % (17:22:58Z), pero las últimas lecturas guardadas seguían siendo A0=0 % a las 00:32:15Z y A3=0.229753 % a las 01:19:17Z; no apareció lectura para los sensores SQL 6/7 en la consulta de los últimos 100 registros. Falta comprobar que ciclos ambientales nuevos lleguen a la API y resolver por qué A2 queda inválido. Consulte la [política de medición](src/sensors/MEASUREMENT_POLICY.md); no interprete “Funcionando” como validación de exactitud.

## Preparación de radio

Para la ruta activa no hace falta editar un header local: introduzca la MAC en **Configuración y comunicación del nodo TECLA > Comunicación con el gateway > MAC Wi-Fi STA del gateway** dentro de `menuconfig`. Esa es la MAC impresa por UART al iniciar el gateway; no use la MAC del router ni la del SoftAP. El país del gateway y el nodo debe coincidir. El canal inicial se usa si NVS no tiene uno aprendido; tras una respuesta válida, el nodo lo guarda y lo busca dentro del rango permitido si el gateway deja de responder. `node_config.local.h` queda para compatibilidad con la variante de escritorio heredada, no es el sitio recomendado para configurar el nodo actual.

El nodo anuncia capacidades/heartbeat cuando despierta; no puede recibir una
consulta del gateway mientras duerme. El gateway consulta el manifiesto de la API,
envía `MANIFEST_CONFIG` si los hashes no coinciden, y espera la confirmación y un
heartbeat actualizado antes de pedir medición. La configuración aplicada se
guarda en un blob NVS versionado con CRC. Sin manifiesto válido o con una ranura
que no corresponda a las capacidades compiladas, el nodo no mide ni reporta como si esa
configuración estuviera aplicada.

Gateway y nodo consultan su MAC STA con `esp_wifi_get_mac(WIFI_IF_STA, ...)` y la imprimen por UART cuando la ruta v3 inicia correctamente. Para el nodo esto ocurre después de iniciar radio v3. Registre las MAC reales al provisionar las asignaciones; no use direcciones inventadas ni trate la MAC como autenticación criptográfica.

La opción `CONFIG_TECLA_NODE_ESPNOW_ENABLE` incluye recepción de `COMMAND_CONFIG`: el nodo valida modo, intervalos, slots y hashes contra el manifiesto aplicado, persiste el estado de la orden y responde `APPLIED` solo después de guardar la configuración/revisión. Tras reiniciar, una orden pendiente espera un despacho nuevo autorizado por el servidor; el nodo no tiene reloj UTC para evaluar vencimiento por sí mismo. El gateway ya incluye el consumidor HTTP status/lease/dispatch, FIFO NVS, envío por radio y reporte de ACK en código v3. Ambos caminos son optativos, desactivados por defecto y aún no se validan en ESP-IDF/hardware de extremo a extremo. Pruebas host del estado: `src/configuracion/command_config_state.*`, `src/storage/command_config_nvs.*` y `tests/command_config_state_test.c`.

La ruta activa lee el ADS1115, descarta la primera conversión al cambiar de canal y filtra varias muestras. Los mV se quedan en el registro local del nodo; no se envían al gateway como humedad. El gateway recibe solo el porcentaje estimado que el nodo acepta tras validar calibración y señal del canal. Antes de conectar una sonda, compruebe que su salida analógica no exceda la alimentación del ADS1115. El porcentaje requiere calibración por sonda y no equivale a humedad volumétrica. Esta documentación no valida físicamente el cableado ni la exactitud de otros canales.

Con radio y sueño habilitados, el nodo manda el promedio de voltaje ADC en cada HEARTBEAT. El porcentaje solo se incluye cuando el voltaje está en rango; de lo contrario el gateway usa la cadencia del manifiesto. La regla de batería vive en el gateway. **La misma regla de cadencia aplica a todas las placas:** si todavía no hay una orden válida guardada en NVS, el nodo usa 30 s; al recibir `next_wake_interval_s` del gateway, guarda ese valor en NVS asociado al `firmware_node_id` y lo usa. Si luego pierde comunicación, conserva la última orden recibida; no vuelve a decidir el intervalo por batería ni sustituye la orden por 30 s. El jitter anti-colisión está en 0 s por defecto, de modo que no añade tiempo a la instrucción. R1 220 kΩ, R2 100 kΩ y rango 2500–3650 mV son valores iniciales no calibrados. El pin ADC depende de la placa y del cableado. El nodo guarda en NVS el canal de una respuesta válida y recorre el rango regional si deja de recibir respuesta. CCMP no está configurado. Sin radio, solo lee sensores localmente y retorna.
