# Modbus for All MCUs

Librería Modbus modular para MCU del ecosistema Arduino: **RTU**, **ASCII**, **TCP** y
**TLS experimental**, con **servidor**, **cliente**, **gateway** y
**agregador** construidos sobre módulos pequeños.

> Estado: **5.0.0-beta.2**. El servidor y el cliente RTU base entran en un
> Arduino Nano (2 KB RAM); ver [docs/AVR.md](docs/AVR.md).  TLS cliente y servidor ESP8266 están en fase experimental; ASCII ya está
> implementado.  La línea estable 4.x sigue en
> [`Merdock1/modbus-esp8266`](https://github.com/Merdock1/modbus-esp8266).

## Arquitectura

```
core/        Frame, RegisterBank, Pdu, Result, Address (sin red, testeable en host)
transport/   Interfaz Port + RtuPort, AsciiPort, TcpPort, TlsPort (experimental)
services/    Server, Client, Gateway, Aggregator
```

`Port` mueve tramas completas. `Server` aplica la PDU a un `RegisterBank`.
`Client` correlaciona respuestas y maneja timeouts. `Gateway` reenvía PDUs entre
dos puertos. `Aggregator` consulta esclavos y los publica en un servidor local.

## Servidor RTU mínimo

```cpp
#include <ModbusForAllMCUs.h>
#include <modbus/RtuPort.h>

uint16_t holding[32] = {0};
modbus::RegisterBank::Block blocks[1];
modbus::RegisterBank bank(blocks, 1);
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
  983 B, servidor ASCII 679 B, cliente ASCII 994 B.
- TCP requiere una pila de red; TLS requiere una placa de 32 bits y una pila TLS
  con autenticación mutua.
- FC08, FC0B/0C, FC2B paginado y el cliente de diagnóstico están implementados
  y cubiertos por pruebas de host; en AVR se desactivan por RAM. Ver
  [CHANGELOG.es.md](CHANGELOG.es.md).

## Licencia

BSD de 3 cláusulas, ver [LICENSE.txt](LICENSE.txt). La línea 5.0 es una base de
código nueva; los proyectos de los que nació y las ideas que toma están
reconocidos en [ACKNOWLEDGMENTS.md](ACKNOWLEDGMENTS.md).
