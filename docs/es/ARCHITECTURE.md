# Arquitectura

```
core/        Frame, RegisterBank, Pdu, Result/Exception, Address, ServerState
transport/   Port + RtuPort, AsciiPort, TcpPort, TlsPort (experimental)
services/    Server, Client, Gateway, Aggregator
```

- `core/` no depende de Arduino ni de red.
- `Port` mueve tramas completas; no interpreta function codes.
- `Server` aplica la PDU a un `RegisterBank` y `DeviceHooks`.
- `Client` correlaciona respuestas, timeouts y eco.
- `Gateway` reenvía PDUs y mantiene una cola TCP→serie.
- `Aggregator` publica holding registers de esclavos en un servidor local.
- Sin CRTP, sin herencia múltiple, sin memoria dinámica en el camino de datos.

## Memoria

- ATmega328P: 32 registros, 2 pendientes, FC14/15/08/2B desactivadas por defecto.
- RTU: servidor 1293 B, cliente 1470 B; ASCII: 1057/1234 B.
- `scripts/avr_budget.sh` verifica RAM y pila en CI.

El documento completo en inglés está en [`../ARCHITECTURE.md`](../ARCHITECTURE.md).
