# Prueba 3: enlace bidireccional ESP-NOW

Firmware ESP-IDF independiente para comprobar en banco la comunicación ESP-NOW bidireccional. No modifica `firmware/nodo`, `firmware/gateway` ni los proyectos de sensores existentes.

## Qué hace

- Mantiene ambas radios activas en modo STA, canal 1; no requiere asociación a un punto de acceso.
- El coordinador inicia con `PING`; el peer responde `PONG` con la misma secuencia como ACK de aplicación. Después alternan turnos.
- Si no llega la respuesta, espera 500 ms y reintenta hasta dos veces. Cuenta envíos aceptados por `esp_now_send`, tramas recibidas, pérdidas, reintentos y duplicados.
- Termina tras 30 s medidos localmente en cada equipo. No compara relojes ni requiere sincronización.
- Usa almacenamiento Wi-Fi en RAM. Llama `nvs_flash_init()` para inicializar ESP-IDF, pero no borra NVS ni guarda datos de configuración.
- No usa API, sensores, deep sleep ni el gateway de producción. BOOT/GPIO0 no es requisito.

`sent` cuenta llamadas aceptadas localmente por `esp_now_send`, incluyendo reintentos; para confirmar el intercambio mira `APP_ACK`. `received` cuenta las tramas válidas que procesa cada placa.

## Relación con las otras pruebas

`Prueba_2` prueba una aplicación nodo/gateway con datos de sensores y ACK. El banco de consumo numerado como Prueba 4 está en la ruta preservada [`Pruebas/Prueba_3`](../Prueba_3/README.md); sus modos TX/RX no validan ACK de aplicación, deduplicación ni reintentos. Esta carpeta separa el enlace físico bidireccional de esos otros objetivos.

## Compilar

Abre una terminal ESP-IDF 5.5.2 en esta carpeta. Usa un directorio `build` y un `sdkconfig` distintos por cada placa/rol; los archivos locales generados están ignorados por Git.

### Dos DevKit ESP32 clásicos

```powershell
idf.py -B build-esp32-coordinator -D SDKCONFIG=sdkconfig.esp32.coordinator set-target esp32
idf.py -B build-esp32-coordinator -D SDKCONFIG=sdkconfig.esp32.coordinator -DTEST_ROLE_COORDINATOR=1 build

idf.py -B build-esp32-peer -D SDKCONFIG=sdkconfig.esp32.peer set-target esp32
idf.py -B build-esp32-peer -D SDKCONFIG=sdkconfig.esp32.peer -DTEST_ROLE_COORDINATOR=0 build
```

### DevKit ESP32 y ESP32-C3

Para usar el C3 como peer, compílalo con su target y configuración separados:

```powershell
idf.py -B build-c3-peer -D SDKCONFIG=sdkconfig.c3.peer set-target esp32c3
idf.py -B build-c3-peer -D SDKCONFIG=sdkconfig.c3.peer -DTEST_ROLE_COORDINATOR=0 build
```

El coordinador se compila con el perfil `build-esp32-coordinator` anterior. También puedes usar ESP32-C3 como coordinador compilando `TEST_ROLE_COORDINATOR=1` en su propio directorio.

## Ejecutar sin pisar la aplicación del equipo

1. Conecta y verifica por separado el modelo, puerto y MAC de cada placa. Los números COM cambian; no los uses como identificación de chip.
2. Mantén ambas placas despiertas y en el mismo canal. Abre primero el monitor del peer; después reinicia el coordinador para que inicie la ventana de 30 s.
3. En los dos monitores espera `READY`, secuencias `PING`/`PONG`, `APP_ACK` y el `RESUMEN` final. Para demostrar recepción, ambos resúmenes deben mostrar `received > 0`; para una ventana limpia, revisa `lost` y `retries`.
4. Antes de escribir una placa, comprueba la tabla de particiones y confirma que `factory` empieza en `0x10000` y tiene al menos 1 MiB. Guarda la aplicación original si necesitas recuperarla.
5. Para conservar NVS y el firmware operativo, escribe únicamente el binario de aplicación en `0x10000`; no uses `erase_flash` ni escribas bootloader o tabla de particiones. Restaura el binario de aplicación guardado al terminar.

Ejemplo de monitor (ajusta puerto, directorio de build y target):

```powershell
idf.py -B build-esp32-coordinator -D SDKCONFIG=sdkconfig.esp32.coordinator -p COM3 monitor
idf.py -B build-esp32-peer -D SDKCONFIG=sdkconfig.esp32.peer -p COM4 monitor
```

No inicies ambos monitores con grandes demoras entre resets: cada placa mide su propia ventana de 30 s desde su arranque. El firmware no necesita relojes sincronizados, pero los arranques cercanos ayudan a que las dos ventanas se solapen.

## Resultado observado en banco

El 7 de diciembre de 2026 se observó intercambio continuo `PING`/`PONG`/`APP_ACK` sin reintentos entre dos ESP32-D0WD-V3: coordinador por COM3 (MAC `38:3E:51:70:78:2C`) y peer por COM4 (MAC `E0:8C:FE:5D:04:EC`). Esto valida ese par de DevKit en las condiciones de esa sesión; no sustituye una prueba de alcance ni valida el ESP32-C3.
