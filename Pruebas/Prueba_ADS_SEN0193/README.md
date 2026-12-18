# Prueba aislada: ADS1115 + SEN0193 (sin radio)

Programa mínimo para validar el ADS1115 y las sondas SEN0193 sin ESP-NOW ni gateway.
Cada ronda lee A0–A3 y muestra por canal la mediana en mV, mínimo, máximo, rango,
el % de humedad y si la lectura es válida.

La conversión a mV, la estimación del % y la validación son **las mismas del nodo**
(se compilan desde `firmware/nodo/src/sensors`): una lectura vale solo si está entre
el valor mojado y el valor seco + margen (150 mV). La calibración se guarda **sin resistencia**
(por defecto seco 2650 mV / mojado 1000 mV).

## Pull-down y Voc
Con un pull-down R (por defecto 47 kΩ) la sonda mide menos (con 2650/1000: seco ≈1568, mojado ≈716 mV).
El programa estima la Voc (lo que mediría sin resistencia) con Rs = a + b·Voc
(a = 10270 Ω, b = 8.37 Ω/mV): Voc = Vmed·(R + a) / (R − Vmed·b), y calcula el % y su
validez sobre la Voc. "Sin sonda" se decide con los mV medidos. Con R = 0 no compensa.

## Hardware
ESP32 WROOM DevKit. ADS1115 **a 3V3** (nunca 5 V): VDD→3V3, GND→GND, SDA→GPIO32,
SCL→GPIO33, ADDR→GND (0x48). Sondas a 3V3, AOUT→A0…A3.

## Configurar (intervalo, pines, calibración)
`idf.py -B build-prueba-ads menuconfig` → **Prueba ADS1115 + SEN0193**:
intervalo en segundos (por defecto 5), muestras por canal, pines, dirección,
**Resistencia de pull-down (Ω)** y seco/mojado de cada canal.

## Compilar y flashear (PowerShell)
```
. C:\esp\v5.5.2\esp-idf\export.ps1
cd <repo>\Pruebas\Prueba_ADS_SEN0193
idf.py -B build-prueba-ads set-target esp32
idf.py -B build-prueba-ads -p COM3 flash monitor
```
Esta prueba reemplaza el firmware del nodo en esa placa; para volver, flashee el
nodo con su `sdkconfig.nodeN`. No borra la NVS (ID del nodo).

## Cómo leer el resultado
- `ADS1115 NO RESPONDE`: problema de I²C/alimentación (3V3, GND, SDA/SCL, ADDR), no de la sonda.
- `SIN SONDA`: ≤ 100 mV (entrada con pull-down o desconectada).
- `AMBIGUO`: 100–300 mV.
- `FUERA DE RANGO: más seco…`: por encima de seco + 150 mV (sonda al aire o entrada flotante).
- `VÁLIDA`: % = (seco − Voc) / (seco − mojado) × 100. De seco a seco+250 da 0 %;
  de mojado−150 a mojado da 100 %. Voc menor que mojado−150 es `SIN SONDA o entrada flotante`.
- Referencia típica SEN0193 a 3.3 V: al aire ~2.5–2.8 V, en agua ~0.9–1.2 V. Calibre cada
  sonda: anote los mV al aire (seco) y dentro de un vaso con agua hasta la línea (mojado).
