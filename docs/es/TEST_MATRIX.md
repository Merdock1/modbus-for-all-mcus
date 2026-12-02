# Matriz de pruebas

- 79 tests host: 64 core/servicios + 15 transporte, ASan/UBSan.
- RTU/ASCII/TCP: loopback, límites, errores CRC/LRC, timeouts, broadcast.
- CONF §9: Unit ID 255, primera/última dirección, bloques y excepciones.
- Fuzzing: 5k PDU + 5k flujos RTU.
- Interoperabilidad: servidor POSIX + cliente Python externo.
- AVR: RTU/ASCII servidor y cliente dentro de 2 KB, presupuesto en CI.
- Seguridad de aplicación: bloques de sólo lectura, bloqueo global, validador
  de escritura (03/06), autorización con `PeerInfo`, `begin()` fallido
  bloqueado, FC11 con capacidad/orden, FC2B estable y FC14/15 validadas.

El detalle completo está en [`../TEST_MATRIX.md`](../TEST_MATRIX.md).
