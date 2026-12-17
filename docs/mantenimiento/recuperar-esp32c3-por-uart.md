# Recuperar una ESP32-C3 (SuperMini) por UART usando otro ESP32

Objetivo: borrar la flash de una C3 que ya no aparece por USB y volver a grabarle el firmware de nodo, usando la ESP32-WROOM DevKit (con CP210x o CH9102) como adaptador USB-serie.

Úselo solo cuando la placa encienda pero Windows no la reconozca por USB. Borrar la flash elimina la identidad y la configuración guardadas en la placa.

## 0. Medir antes de conectar nada

Multímetro en voltaje DC, la C3 alimentada por su USB:

- 3V3 a GND: debe dar unos 3.3 V (3.2 a 3.4 V está bien).
- 5V a GND: unos 5 V.
- Toque el chip con el dedo uno o dos minutos: no debe calentarse.

Si 3V3 da 0 V o muy bajo, o el chip se calienta, hay un corto o el regulador está dañado. En ese caso no continúe: esa placa no se arregla por UART.

Con la placa desconectada también puede medir resistencia entre 3V3 y GND: si marca casi 0 Ω (pitido de continuidad), hay corto.

## Método A (recomendado): DevKit con EN a GND, como puente "pasivo"

Al poner EN del DevKit a GND, su ESP32 queda apagado (en reset) y el chip USB (CP210x/CH9102) queda libre en los pines TX y RX. No hay que programar nada en el DevKit.

### Cableado

| DevKit WROOM            | ESP32-C3 SuperMini        | Nota |
|-------------------------|---------------------------|------|
| EN  → GND (del DevKit)  | —                         | Puente en el mismo DevKit; deja su ESP32 apagado |
| TX (TX0, GPIO1)         | GPIO21 (TX)               | **TX con TX** (no se cruzan en este método) |
| RX (RX0, GPIO3)         | GPIO20 (RX)               | **RX con RX** |
| 3V3                     | 3V3                       | La C3 se alimenta del DevKit |
| GND                     | GND                       | Tierra común, obligatoria |
| —                       | GPIO9 → GND               | Solo para entrar en modo descarga |

Por qué TX con TX: los pines rotulados TX/RX del DevKit son los del ESP32 apagado. El chip USB transmite por el pin RX0 y recibe por el pin TX0, así que hacia la C3 van "derechos".

Reglas:
- No conecte el USB de la C3 al mismo tiempo (que la alimente solo el DevKit).
- No conecte nada a GPIO8 ni GPIO2 de la C3 (también son pines de arranque).
- Si la placa no tiene pines soldados, asegure que los cables hagan buen contacto; un falso contacto parece "placa muerta".

### Entrar en modo descarga

1. Con GPIO9 de la C3 a GND, conecte el USB del DevKit a la PC.
2. Si ya estaba conectado: con GPIO9 a GND, pulse RST de la C3 (o toque su EN/RST a GND un instante).
3. En el Administrador de dispositivos aparece el puerto del DevKit (por ejemplo COM8, "Silicon Labs CP210x" o "USB-Enhanced-SERIAL CH9102"). Ese es el puerto que se usa.

Comprobación opcional sin esptool: abra PuTTY o el monitor serie a 115200 en ese COM y pulse RST de la C3.
- Con GPIO9 a GND debe salir algo como `ESP-ROM:esp32c3...` y `waiting for download`.
- Sin GPIO9 a GND, arranca normal y salen mensajes del firmware (o del bootloader).
Si sale eso, el cableado está bien. Cierre PuTTY antes de usar esptool.

### Comandos (PowerShell de ESP-IDF 5.5)

Cambie COM8 por su puerto. Se usa `--before no_reset` porque el DevKit no puede reiniciar la C3 solo; usted ya la dejó en modo descarga con GPIO9.

```powershell
# 1) Ver que responde (no cambia nada)
python -m esptool --chip esp32c3 -p COM8 -b 115200 --before no_reset --after no_reset flash_id

# 2) Borrar toda la flash (también borra NVS: identidad del nodo y manifiesto)
python -m esptool --chip esp32c3 -p COM8 -b 115200 --before no_reset --after no_reset erase_flash
```

Después de borrar: quite el cable de GPIO9 a GND, desconecte y conecte la C3 a su propio USB (sin el DevKit). Si ahora sí aparece en Windows como COM (VID 303A), el USB estaba bien y el problema era el firmware. Si sigue sin aparecer, el USB nativo de esa placa está dañado, pero la C3 sigue sirviendo y se programa siempre por UART como aquí.

### Grabar el perfil de nodo

Compile el nodo como en [procedimientos.md](procedimientos.md), paso 2 (por ejemplo `idf.py -B build-nodo2 -D SDKCONFIG=sdkconfig.node2 build`). La carpeta de build queda como `$buildDir`.

Para grabar, vuelva a poner la C3 en modo descarga (GPIO9 a GND + RST) y grabe con esptool usando el archivo `flash_args` que genera la compilación:

```powershell
cd $buildDir
python -m esptool --chip esp32c3 -p COM8 -b 115200 --before no_reset --after no_reset write_flash "@flash_args"
```

Al terminar: quite GPIO9 de GND y pulse RST. La consola del nodo está configurada en UART0 a 115200, así que puede ver los mensajes con `idf.py -p COM8 monitor` por el mismo DevKit, aunque el USB de la C3 no funcione. Como la flash se borró, el nodo no tiene `firmware_node_id`: arranca con un ID provisional tomado de su MAC, aparece en Detectados y recibe su ID del gateway en cuanto la placa esté vinculada en la web (ver procedimientos, pasos 4 y 5).

Nota: en esptool v5 los nombres llevan guion (`erase-flash`, `write-flash`, `--before no-reset`); los de guion bajo siguen funcionando con un aviso.

## Método B (alternativa): sketch puente en el ESP32

Útil si el DevKit no tiene pin EN accesible o el método A falla. El ESP32 corre un programa que copia bytes entre el USB y su Serial2.

```cpp
// Puente USB <-> UART para ESP32 (WROOM). Arduino IDE, placa "ESP32 Dev Module".
// C3 conectada a Serial2: GPIO16 = RX2, GPIO17 = TX2.
void setup() {
  Serial.begin(115200);
  Serial2.begin(115200, SERIAL_8N1, 16, 17);
}
void loop() {
  while (Serial.available())  Serial2.write(Serial.read());
  while (Serial2.available()) Serial.write(Serial2.read());
}
```

Cableado (aquí **sí se cruzan**):

| DevKit WROOM   | ESP32-C3 |
|----------------|----------|
| GPIO17 (TX2)   | GPIO20 (RX) |
| GPIO16 (RX2)   | GPIO21 (TX) |
| 3V3            | 3V3 |
| GND            | GND |
| —              | GPIO9 → GND para descarga |

Se usan los mismos comandos de arriba, siempre con `-b 115200` (el puente va fijo a esa velocidad) y `--before no_reset`.
