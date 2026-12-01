# Modbus for All MCUs

Librería Modbus modular para MCU del ecosistema Arduino: **RTU**, **ASCII**, **TCP** y,
más adelante, **TLS**, con **servidor**, **cliente**, **gateway** y
**agregador** construidos sobre módulos pequeños.

> Estado: **5.0.0-alpha.2**. El servidor y el cliente RTU base entran en un
> Arduino Nano (2 KB RAM); ver [docs/AVR.md](docs/AVR.md).  TLS cliente y servidor ESP8266 están en fase experimental; ASCII ya está
> implementado.  La línea estable 4.x sigue en
> [`Merdock1/modbus-esp8266`](https://github.com/Merdock1/modbus-esp8266).

## Arquitectura

```
core/        Frame, RegisterBank, Pdu, Result, Address (sin red, testeable en host)
transport/   Interfaz Port + RtuPort, TcpPort
services/    Server, Client, Gateway, Aggregator
```

`Port` mueve tramas completas. `Server` aplica la PDU a un `RegisterBank`.
`Client` correlaciona respuestas y maneja timeouts. `Gateway` reenvía PDUs entre
dos puertos. `Aggregator` consulta esclavos y los publica en un servidor local.

## Ejemplos

- `RtuServer` / `RtuClient`: AVR, ESP32 y STM32.
- `TcpServer` / `TcpClient`: ESP8266/ESP32.
- `GatewayRtuToTcp`, `GatewayTcpToRtu`, `GatewayTcpToTcp`, `GatewayRtuToRtu`.
- `Aggregator`.

Ver [examples/README.md](examples/README.md) y la [documentación en español](docs/es/README.md).

## Estado y límites

- La API 5.0 es incompatible con 4.x; es una reescritura en alfa.
- En ATmega328P: 32 registros por defecto, 4 transacciones pendientes y FC14/15
  desactivadas por RAM.
- TCP requiere una pila de red; TLS requiere una placa de 32 bits y una pila TLS
  con autenticación mutua.
- Las funciones FC08, FC0B/0C, FC2B paginado y el cliente de diagnóstico están
  en desarrollo; ver [CHANGELOG.md](CHANGELOG.md).
