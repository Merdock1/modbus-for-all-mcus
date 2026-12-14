# Ejemplos

Cada ejemplo tiene arriba un bloque `USER SETTINGS`: pines serie, velocidad, número de
unidad, credenciales de WiFi y la IP del equipo de arriba. Cambiá sólo esos valores.

¿Primera vez?  Empezá por [../../docs/es/GETTING_STARTED.md](../../docs/es/GETTING_STARTED.md):
arma `es/PrimerEsclavoRtu`, `es/PrimerMaestroRtu`, `es/PrimerEsclavoTcp` y `es/PrimerMaestroTcp`
paso a paso.

¿Venís de otra librería?  La tabla de equivalencias está en
[../../docs/es/MIGRATION.md](../../docs/es/MIGRATION.md), y cada fila nombra el ejemplo del
que sale.

## Matriz de placas

| Ejemplo | AVR | ESP32 | STM32 | Notas |
|---|---|---|---|---|
| `es/PrimerEsclavoRtu` | sí | sí | sí | el esclavo RTU de la guía: cuatro registros, cuatro bobinas |
| `es/PrimerMaestroRtu` | sí | sí | sí | el maestro RTU de la guía: los lee y los escribe |
| `es/PrimerEsclavoRtuSoftSerial` | sí | no | no | el mismo esclavo en un Uno/Nano con el bus en SoftwareSerial, USB libre (8N1) |
| `es/PrimerMaestroRtuSoftSerial` | sí | no | no | el mismo maestro en un Uno/Nano con el bus en SoftwareSerial, USB libre (8N1) |
| `es/PrimerEsclavoTcp` | no | sí | no | el mismo esclavo por WiFi (ESP32, ESP8266) |
| `es/PrimerMaestroTcp` | no | sí | no | el mismo maestro por WiFi (ESP32, ESP8266) |
| `RtuServer` | sí | sí | sí | un UART; la RAM del Nano está en `docs/AVR.md` |
| `RtuServerOnWrite` | sí | sí | sí | aviso después de una escritura del maestro |
| `EasyRtuSlave` | sí | sí | sí | capa fácil: el esclavo en un objeto (unidad 1) |
| `EasyRtuMaster` | sí | sí | sí | capa fácil: sondea a `EasyRtuSlave` y le manda una orden confirmada, con reintentos; los dos andan juntos tal como vienen |
| `SlaveReadWrite` | sí | sí | sí | los cinco casos de un esclavo, capa fácil |
| `SlaveReadWriteCore` | sí | sí | sí | lo mismo con la librería principal |
| `MasterReadWrite` | sí | sí | sí | sondea y escribe dos esclavos |
| `MasterReadWriteCore` | sí | sí | sí | lo mismo con `PollTable` |
| `TcpSlaveReadWrite` | no | sí | no | el esclavo por WiFi |
| `RtuToTcpBridge` | no | sí | no | lecturas RTU publicadas a un SCADA |
| `ServerAllFunctions` | sí | sí | sí | un esclavo que responde a toda la tabla de funciones; en placas de 2 KB los códigos opcionales responden excepción 01 |
| `ClientAllFunctions` | sí | sí | sí | un maestro que manda todos los códigos de función una vez, contra `ServerAllFunctions`; el resultado por consola o en el LED |
| `AsciiServer` | sí | sí | sí | un UART, 7E1 (Modbus ASCII) |
| `AsciiClient` | sí | sí | sí | un UART |
| `TcpServer` | no | sí | no | WiFi de ESP8266/ESP32 |
| `TcpClient` | no | sí | no | WiFi de ESP8266/ESP32 |
| `GatewayRtuToTcp` | no | sí | no | servidor RTU + cliente TCP |
| `Aggregator` | no | sí | no | servidor TCP alimentado por esclavos RTU |

Los ejemplos TCP necesitan WiFi: ESP8266 o ESP32.  Ethernet por cable (W5100/W5500) no está
soportado en esta versión (previsto para la 5.1); en AVR/STM32 quedate con los ejemplos RTU.

## Cableado RTU

- AVR: `Serial` en los pines 0 (RX) / 1 (TX), o un `SoftwareSerial`/`AltSoftSerial`.
- ESP32: `Serial1` en GPIO18 (RX) / GPIO17 (TX).  Los dos están con `#ifndef`, así que se cambian en el sketch o desde la compilación (`-DMB_RX=4 -DMB_TX=5`).  Las placas con PSRAM (ESP32-CAM, WROVER) usan GPIO16/17 para eso: ahí elegí pines libres.  Un ESP32 necesita los pines en `begin()`; sin ellos `Serial1` no sale por ningún pin.
- STM32: `Serial1` en PA10/PA9 en una Black Pill; es también `Serial` salvo que la placa tenga activado el USB CDC.
- **Módulo de auto-dirección** (sólo TX/RX/VCC/GND): dejá `MB_DE_PIN = -1`.
- **MAX485**: uní DE y /RE a un GPIO y poné ese pin en `MB_DE_PIN`.

## Dos placas, un bus

`EasyRtuSlave` y `EasyRtuMaster` andan uno contra el otro tal como vienen, sin cambiar
ningún ajuste:

```
placa A: EasyRtuSlave,  unidad 1: HR0 entrada analógica, HR1 segundos, HR2 consigna, COIL0 = LED
placa B: EasyRtuMaster, lee HR0..HR2 de la unidad 1 cada 200 ms y ordena COIL0 encendida
         cuando HR0 > 512; la orden cuenta como entregada solo cuando el esclavo la
         confirma, y si no, se reintenta hasta 3 veces
las dos en 9600 8E1; ESP32 en GPIO18 (RX) / GPIO17 (TX)
A/B y GND unidos entre los dos módulos RS-485; 120 ohm en las dos puntas.
```

## Las dos trampas del banco

- En un Nano con el módulo en D0/D1, el cable USB tiene que estar afuera mientras se usa el
  bus: D0 está compartido entre el módulo y el puente USB.
- Una placa de 5 V no alimenta directamente una de 3,3 V; entre ellas van los transceptores
  RS-485, no cables.
