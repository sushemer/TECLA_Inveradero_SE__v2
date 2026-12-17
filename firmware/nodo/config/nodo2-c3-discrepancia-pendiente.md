# Nodo 2 C3: pinout acordado y validación física pendiente

**Decisión de pinout registrada por el usuario:** divisor de batería en GPIO0 / ADC1_CH0, DHT22 DATA en GPIO4 y VEML7700 por I²C en SDA GPIO5 / SCL GPIO6 (dirección 0x10). Esto resuelve la discrepancia anterior entre los perfiles de software. El cableado de la placa individual aún no se ha comprobado en esta sesión porque los ESP32 están desconectados.

## Perfil preparado

El perfil sdkconfig.install-node2 y nodo2-c3-install-candidate.defaults deben reflejar:

- Target ESP32-C3.
- DHT22 habilitado, DATA en GPIO4.
- VEML7700 habilitado; SDA GPIO5, SCL GPIO6.
- Divisor de batería en ADC1_CH0, GPIO0; la relación del divisor se configura aparte.
- Cadencia inicial de respaldo: 30 s.
- Sueño profundo habilitado para la versión de instalación.
- Consola de provisionamiento deshabilitada en el perfil final.

El firmware_node_id se conserva/provisiona aparte en NVS; no es la MAC ni el ID SQL. La MAC STA real de la placa y la del gateway también se verifican/vinculan por separado.

## Builds anteriores

El perfil y build build-install-node2-20261208 son anteriores a este acuerdo: seleccionan DHT22 GPIO3 y batería ADC1_CH4/GPIO4. **No reutilizar ese build para instalar.** Este cambio modifica perfiles fuente; no recompila ni flashea la placa.

## Pendiente al conectar la placa

1. Confirmar en la unidad física continuidad de DATA→GPIO4, divisor→GPIO0, SDA→GPIO5 y SCL→GPIO6.
2. Revisar la alimentación/divisor antes de conectar batería.
3. Confirmar la identidad firmware_node_id de Nodo 2, su MAC física y el vínculo ya registrado.
4. Generar un build limpio desde el perfil actualizado, revisar el sdkconfig.h generado y probar comunicación antes de cerrar la instalación.