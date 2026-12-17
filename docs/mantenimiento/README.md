# Mantenimiento del sistema embebido

Guía técnica breve para quien mantenga o continúe el firmware de nodos y gateway. No sustituye a los manuales de usuario y de administrador: aquí se explica cómo funciona cada parte y cómo se conecta con la plataforma web.

Actualizado: 17-dic-2026, rama `test`.

## El sistema completo

```
 Nodos ESP32 (sensores, batería, deep sleep)
     │  ESP-NOW (radio 2.4 GHz, sin router)
     ▼
 Gateway ESP32-C5  ── página local en su punto de acceso (192.168.4.1)
     │  Wi-Fi + HTTPS, cabeceras X-Gateway-Id / X-Gateway-Key
     ▼
 API Express (Railway)  ──►  MySQL
     ▲
     │  HTTPS + JWT del usuario
 Web React (Vercel)  ◄── navegador
```

| Repositorio | Contiene |
|---|---|
| `TECLA_Inveradero_SE__v2` (este) | Firmware de nodos y gateway (`firmware/`), circuitos (`Circuito/`), prototipos y resultados de banco (`Pruebas/`). |
| `CimaInvernadero` | Web, API y base de datos. Su guía equivalente está en `docs/mantenimiento/`. |

El nodo nunca habla con la API: solo con el gateway. El gateway es el único equipo que conoce la API y el único que guarda el manifiesto (la lista de nodos y sensores que le asignó la web).

## Equipos instalados

| Equipo | Placa | Sensores |
|---|---|---|
| Nodos 1 y 3 | ESP32-C3 SuperMini | DHT22 (GPIO4), divisor de batería (GPIO0) |
| Nodo 2 | ESP32-C3 SuperMini | DHT22, VEML7700 (luz, I²C), divisor de batería |
| Nodo 4 | ESP32-WROOM-32 | ADS1115 (**siempre a 3V3**) + hasta 4 sondas SEN0193 de humedad del sustrato (A0–A3, porcentaje experimental) |
| Gateway | Waveshare ESP32-C5-WIFI6-KIT-N16R8 | LED de estado WS2812 en GPIO27 |

Detalle por equipo en `docs/manuales/` (fichas de nodos, `gateway-c5.md`, `inventario-hardware.md`, `alimentacion-cableado.md`).

## Documentos de esta carpeta

- [firmware.md](firmware.md): estructura del código, configuración, ciclo del nodo y del gateway.
- [integracion-plataforma.md](integracion-plataforma.md): qué intercambia el gateway con la API, identidades y fallas frecuentes.
- [procedimientos.md](procedimientos.md): paso a paso para preparar la PC, compilar y grabar, dar de alta o reemplazar un nodo, cambiar Wi-Fi, intervalo y alimentación, y precauciones de hardware.
- [recuperar-esp32c3-por-uart.md](recuperar-esp32c3-por-uart.md): recuperar una C3 que no aparece por USB.

Antes de afirmar que algo funciona en placa, revise [STATUS_CANDIDATO.md](../../firmware/STATUS_CANDIDATO.md): distingue lo probado físicamente de lo que solo compila o pasa pruebas en PC.
