# Procedimientos de mantenimiento del firmware

Pasos concretos para las tareas más comunes. Cada uno indica qué se toca en el equipo y qué en la web. Antes de grabar una placa, anote qué firmware tenía y por qué la cambia.

## 1. Preparar la PC

En la PC del proyecto hay **dos instalaciones de ESP-IDF 5.5.2**. Use siempre la de `C:\esp\v5.5.2\esp-idf` para no mezclar herramientas:

```bat
C:\esp\v5.5.2\esp-idf\export.bat
cd <ruta>\TECLA_Inveradero_SE__v2\firmware\nodo      (o firmware\gateway)
idf.py --version
```

`idf.py --version` debe responder `v5.5.2`. Si responde otra versión o no encuentra `idf.py`, cierre la terminal, abra una nueva y vuelva a ejecutar `export.bat`.

En el Administrador de dispositivos de Windows identifique el puerto COM de la placa (CP210x o CH9102 en el WROOM, "USB JTAG/serial" con VID 303A en las C3 y el C5).

## 2. Compilar y grabar un nodo

Cada nodo usa su propio archivo de configuración (`sdkconfig.nodeN`) y su propia carpeta de build, para que un nodo no herede la configuración de otro.

**Nodo 4 (ESP32-WROOM):**

```bat
idf.py -B build-nodo4 -D SDKCONFIG=sdkconfig.node4 build
idf.py -B build-nodo4 -D SDKCONFIG=sdkconfig.node4 -p COMx flash monitor
```

**Nodo nuevo o C3 (primera vez):** parta de la plantilla de `config/` que corresponda:

```bat
idf.py -B build-nodo2 -D SDKCONFIG=sdkconfig.node2 -D "SDKCONFIG_DEFAULTS=config/nodo2-c3-install-candidate.defaults" set-target esp32c3
idf.py -B build-nodo2 -D SDKCONFIG=sdkconfig.node2 menuconfig
idf.py -B build-nodo2 -D SDKCONFIG=sdkconfig.node2 -p COMx flash monitor
```

- `set-target` rehace el archivo de configuración desde la plantilla. Úselo solo la primera vez; nunca sobre un `sdkconfig.nodeN` que ya funciona.
- En `menuconfig` revise: comunicación ESP-NOW encendida, MAC del gateway, sensores conectados y sus pines.
- `monitor` muestra el arranque. Salga con `Ctrl+]`.

## 3. Compilar y grabar el gateway

1. Compruebe que existe `firmware/gateway/src/configuracion/gateway_config.local.h`. Si no existe, cópielo de `configuracion_gateway.ejemplo.h` y escriba el ID y la clave que dio la web al registrar el gateway. Este archivo no se sube a Git.
2. Compile y grabe:

```bat
cd firmware\gateway
idf.py -B build-c5 set-target esp32c5      (solo la primera vez)
idf.py -B build-c5 menuconfig
idf.py -B build-c5 -p COMx flash monitor
```

3. En el monitor anote la **MAC STA** que imprime al arrancar: es la que se escribe en el `menuconfig` de cada nodo.
4. Si cambia la MAC del gateway (gateway nuevo), hay que recompilar y grabar todos los nodos con la MAC nueva.

## 4. Dar de alta un nodo nuevo

1. Compile y grabe el nodo (paso 2) con la comunicación ESP-NOW encendida.
2. Enciéndalo cerca del gateway. En unos segundos aparece en la web, en Configuración → Gateways → **Detectados**, con su MAC.
3. En la web, cree la ficha del nodo (Nodos → Registrar nodo), elija zona, tipo de alimentación e intervalo, y asígnele sus sensores. En cada sensor escriba el **ID en el firmware** exacto (`dht22-1`, `veml7700-1`, `sen0193-1` … `sen0193-4`, según lo activado en `menuconfig`); si no coincide, sus lecturas se descartan sin aviso. Ver `integracion-plataforma.md`.
4. En Detectados, use **Aceptar y vincular** y elija esa ficha. Si la placa no es suya (otro equipo cercano), use **Rechazar**: solo deja de mostrarse y se puede **Restaurar** después.
5. El gateway descarga el manifiesto nuevo y entrega al nodo su ID. El nodo lo guarda y **se reinicia una vez**: es normal.
6. Compruebe en la página local del gateway que el nodo reporta, y en la web que aparecen lecturas.

## 5. Reemplazar la placa de un nodo

Útil cuando una placa se daña y se pone otra en la misma caja, con los mismos sensores.

1. Grabe la placa nueva con la misma configuración que la anterior (mismo `sdkconfig.nodeN`).
2. Anote su MAC (monitor serie o Detectados).
3. En la web, en el nodo vinculado, use **Reemplazar placa** y escriba o elija la MAC nueva. El historial de lecturas y los sensores se conservan.
4. Espere a que el nodo reciba su ID y reinicie. Verifique que llegan lecturas.

Para pasar un nodo a otro gateway, use **Mover a este gateway** desde el gateway de destino.

## 6. Cambiar intervalo o tipo de alimentación

Se hace solo en la web, en la ficha del nodo (Nodos → Editar): "Intervalo entre lecturas (s)" y tipo de alimentación. No se recompila nada.

- **Intervalo base:** de 30 a 65535 s. El nodo lo recibe en su siguiente despertar.
- **Batería:** con intervalos de 600 s o más, el gateway alarga la cadencia cuando la batería baja (umbrales en el `menuconfig` del gateway y en su página local).
- **Corriente directa:** la web deja de mostrar batería y el gateway usa el intervalo tal cual.
- La web marca al nodo **sin conexión** cuando pasan 2 × su intervalo sin reportes (600 s si no tiene intervalo).

## 7. Cambiar el Wi-Fi o la dirección de la API del gateway

1. Conéctese con el teléfono o la computadora a la red Wi-Fi que crea el gateway (nombre configurado en `menuconfig`, por defecto `TECLA-Gateway`).
2. Abra `http://192.168.4.1` y vaya a **Configuración**.
3. Busque la red, escriba la contraseña y, si hace falta, la dirección base de la API (termina en `/api`). Guarde.
4. En la pestaña **Conexión** confirme que conecta al router y que la API responde. El LED debe quedar verde.

El ID y la clave del gateway no se cambian aquí: van compilados.

## 8. Si se pierde la clave del gateway

La web muestra la clave una sola vez y no se puede recuperar. Registre un gateway nuevo en la web, ponga su ID y clave en `gateway_config.local.h`, recompile y grabe el C5, y use **Mover a este gateway** para pasarle los nodos. El gateway viejo se puede borrar si no tiene historial.

## 9. Recuperar una ESP32-C3 que no aparece por USB

Varias C3 SuperMini encienden pero Windows no las reconoce. Se pueden borrar y grabar por su UART usando el WROOM como adaptador. Procedimiento completo en [recuperar-esp32c3-por-uart.md](recuperar-esp32c3-por-uart.md). Al borrar la flash se pierde la identidad: la placa vuelve a aparecer en Detectados y hay que vincularla de nuevo (paso 5).

## 10. Precauciones de hardware

- **El ADS1115 se alimenta siempre a 3V3, nunca a 5 V.** Alimentado a 5 V dejó la flash del WROOM del Nodo 4 sin responder.
- Mida 3V3 y GND con multímetro antes de conectar una placa sospechosa. Si 3V3 marca 0 V o el chip se calienta, no siga.
- No conecte al mismo tiempo el USB de una placa y otra fuente de 3V3.
- La humedad del sustrato (SEN0193) es un porcentaje experimental: no se usa para decidir riego hasta calibrar cada sonda.
- Cambio de pila y apagado seguro: vea `docs/manuales/procedimiento-sustitucion-pila-y-reinicio.md`.
