# Modbus for All MCUs

Librería Modbus modular para MCU del ecosistema Arduino: **RTU**, **ASCII**, **TCP** y
**TLS experimental**, con **servidor**, **cliente**, **gateway** y
**agregador** construidos sobre módulos pequeños.

**¿Primera vez?**  Empezá por [docs/es/GETTING_STARTED.md](docs/es/GETTING_STARTED.md): un
esclavo y un maestro paso a paso, por RS-485 y por WiFi.  Los seis sketches terminados están
entre los ejemplos.

> Estado: **5.0.0-beta.3**. El servidor y el cliente RTU base entran en un
> Arduino Nano (2 KB RAM); ver [docs/AVR.md](docs/AVR.md).  TLS cliente y servidor ESP8266 están en fase experimental; ASCII ya está
> implementado.  La línea 4.x es otra base de código: vive en
> [`Merdock1/modbus-esp8266`](https://github.com/Merdock1/modbus-esp8266) (etiquetas `v4.2.0`,
> `v4.3.0`), que es una bifurcación de
> [`emelianov/modbus-esp8266`](https://github.com/emelianov/modbus-esp8266), a su vez
> bifurcación de [`andresarmento/modbus-esp8266`](https://github.com/andresarmento/modbus-esp8266).
> La API 5.0 no es compatible a propósito; ver [ACKNOWLEDGMENTS.md](ACKNOWLEDGMENTS.md).

## Arquitectura

```
core/        Frame, RegisterBank, Pdu, Result, Address (sin red, testeable en host)
transport/   Interfaz Port + RtuPort, AsciiPort, TcpPort, TlsPort (experimental)
services/    Server, Client, Gateway, Aggregator
```

`Port` mueve tramas completas. `Server` aplica la PDU a un `RegisterBank`.
`Client` correlaciona respuestas y maneja timeouts. `Gateway` reenvía PDUs entre
dos puertos. `Aggregator` consulta esclavos y los publica en un servidor local.

## Funciones Modbus soportadas

Están implementados todos los códigos de función públicos de la especificación Modbus
(*MODBUS Application Protocol V1.1b3*, sección 5.1), como esclavo y como maestro.  El único
que queda afuera es 43/13 (CANopen), que responde excepción 01.

¿Recién llegás a Modbus?  [docs/es/FUNCTION_CODES.md](docs/es/FUNCTION_CODES.md) recorre las
funciones una por una, con los bytes de cada ejemplo de la especificación.
[docs/es/CONFORMANCE.md](docs/es/CONFORMANCE.md) tiene la corrida de las comprobaciones
oficiales de conformidad en placas reales, por TCP y por RTU.

| FC | Hex | Nombre | En el esclavo | Llamada del maestro |
|---|---|---|---|---|
| 1 | 0x01 | Leer bobinas | siempre | `readCoils` |
| 2 | 0x02 | Leer entradas discretas | siempre | `readDiscreteInputs` |
| 3 | 0x03 | Leer registros holding | siempre | `readHolding` |
| 4 | 0x04 | Leer registros de entrada | siempre | `readInputRegisters` |
| 5 | 0x05 | Escribir una bobina | siempre | `writeCoil` |
| 6 | 0x06 | Escribir un registro | siempre | `writeSingle` |
| 7 | 0x07 | Leer estado de excepción | necesita ganchos | `readExceptionStatus` |
| 8 | 0x08 | Diagnóstico | opción de compilación `MODBUS_ENABLE_DIAGNOSTICS` | `diagnostics` |
| 11 | 0x0B | Contador de eventos | opción de compilación `MODBUS_ENABLE_DIAGNOSTICS` | `readCommEventCounter` |
| 12 | 0x0C | Registro de eventos | opción de compilación `MODBUS_ENABLE_DIAGNOSTICS` | `readCommEventLog` |
| 15 | 0x0F | Escribir varias bobinas | siempre | `writeCoils` |
| 16 | 0x10 | Escribir varios registros | siempre | `writeHolding` |
| 17 | 0x11 | Informar ID del servidor | necesita ganchos | `reportServerId` |
| 20 | 0x14 | Leer registro de archivo | opción `MODBUS_ENABLE_FILE_RECORDS` + ganchos | `readFileRecord` |
| 21 | 0x15 | Escribir registro de archivo | opción `MODBUS_ENABLE_FILE_RECORDS` + ganchos | `writeFileRecord` |
| 22 | 0x16 | Escribir registro con máscara | siempre | `maskWrite` |
| 23 | 0x17 | Leer/escribir varios registros | siempre | `readWriteHolding` |
| 24 | 0x18 | Leer cola FIFO | necesita ganchos | `readFifo` |
| 43 | 0x2B / 0x0E | Leer identificación del equipo | opción `MODBUS_ENABLE_DEVICE_ID` + ganchos | `readDeviceId` |

- **siempre**: lo responde el banco de registros; no hay nada que escribir.
- **necesita ganchos** (*hooks*): la respuesta no es un registro, así que el sketch la da en una
  clase chica derivada de `modbus::DeviceHooks`.  Sin ganchos el esclavo responde excepción 01.
- **solo línea serie** (07, 0B, 0C, 11): la especificación las define para línea serie
  (APP 6.7, 6.9, 6.10, 6.13), así que por TCP el esclavo contesta excepción 01.  Una pasarela
  sí las reenvía a un esclavo serie.
- **opción de compilación**: viene compilada por defecto en ESP8266, ESP32 y STM32, y apagada
  por defecto en las placas con 2 KB de RAM (Uno, Nano), donde responde excepción 01.  Cómo
  encenderla, y cuánto cuesta cada una en bytes, está en [docs/es/AVR.md](docs/es/AVR.md).

Un sketch que responde a toda la tabla, con cada gancho comentado, es
[examples/es/ServidorTodasLasFunciones](examples/es/ServidorTodasLasFunciones/).  Lo que hace
el esclavo con cada código, campo por campo, está en [docs/es/PROTOCOL.md](docs/es/PROTOCOL.md).

## Servidor RTU mínimo

```cpp
#include <ModbusForAllMCUs.h>
#include <modbus/RtuPort.h>

uint16_t holding[32] = {0};
modbus::RegisterBank::Block blocks[1];
modbus::RegisterBank bank(blocks);
modbus::RtuPort port(Serial, -1);
modbus::Server server(port, bank, 1);

void setup() {
    Serial.begin(9600, SERIAL_8E1);
    bank.addBlock(modbus::Area::Holding, 0, holding, 32);
    server.begin();  // valida la unidad y arranca el puerto
}
void loop() { server.task(); }
```

Protección de escritura:

```cpp
bank.addBlock(modbus::Area::Holding, 100, constantes, 4,
              modbus::BlockAccess::ReadOnly);
bank.setWriteValidator(validador, &app); // Ok / 03 / 04 / 06
bank.setReadOnly(true);                  // mantenimiento
```

## Capa fácil (sólo serie)

```cpp
#include <ModbusEasy.h>

enum : uint16_t { ANALOG_IN, SETPOINT, TOTAL };
uint16_t reg[TOTAL];
ModbusRtuSlave slave(Serial, 1);

void setup() { slave.holding(0, reg, TOTAL); slave.begin(9600); }
void loop()  { slave.task(); reg[ANALOG_IN] = analogRead(A0); }
```

`ModbusRtuMaster` hace lo mismo para un maestro: se describe la tabla de sondeo
una vez y se llama `task()` en `loop()`. Ver [docs/es/API.md](docs/es/API.md) y los pines serie de cada placa en
[docs/es/PINS.md](docs/es/PINS.md).

Aviso de escritura: `server.onWrite(callback)` se ejecuta una vez por escritura
aceptada del maestro (FC05/06/0F/10/16/17) y permite guardar un setpoint o
accionar algo sin comparar valores en cada vuelta. Cuesta 4 B de RAM y ~230 B de
flash en Uno; se apaga con `-DMODBUS_ENABLE_ON_WRITE=0`.

La API completa está en [docs/API.md](docs/API.md) y su versión en español en
[docs/es/API.md](docs/es/API.md).

¿Venís de `modbus-esp8266`, `SimpleModbusSlave` o `SimpleModbusMaster`?
La tabla de equivalencias está en [docs/es/MIGRATION.md](docs/es/MIGRATION.md).

## Ejemplos

- `EasyRtuSlave` / `EasyRtuMaster`: capa fácil, para empezar.
- `RtuServer` / `RtuClient`: AVR, ESP32 y STM32.
- `TcpServer` / `TcpClient`: ESP8266/ESP32.
- `GatewayRtuToTcp`, `GatewayTcpToRtu`, `GatewayTcpToTcp`, `GatewayRtuToRtu`.
- `Aggregator`.

Ver [examples/README.md](examples/README.md) y la [documentación en español](docs/es/README.md).

## Estado y límites

- La API 5.0 es incompatible con 4.x; es una reescritura en beta.
- En ATmega328P: 32 registros por defecto, 2 transacciones pendientes y
  FC14/15/08/2B desactivadas por RAM. Medido: servidor RTU 668 B, cliente RTU
  984 B, servidor ASCII 679 B, cliente ASCII 995 B.
- Modbus TCP está soportado y probado por WiFi en ESP8266/ESP32; Ethernet por cable
  (W5100/W5500) no, está previsto para la 5.1.  TLS requiere una placa de 32 bits y una
  pila TLS con autenticación mutua.
- FC08, FC0B/0C, FC2B paginado y el cliente de diagnóstico están implementados
  y cubiertos por pruebas de host; en AVR se desactivan por RAM. Ver
  [CHANGELOG.es.md](CHANGELOG.es.md).

## Licencia

BSD de 3 cláusulas, ver [LICENSE.txt](LICENSE.txt). La línea 5.0 es una base de
código nueva; los proyectos de los que nació y las ideas que toma están
reconocidos en [ACKNOWLEDGMENTS.md](ACKNOWLEDGMENTS.md).
