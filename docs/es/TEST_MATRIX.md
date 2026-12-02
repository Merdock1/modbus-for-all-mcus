# Matriz de pruebas

- 68 tests host: 54 core/servicios + 14 transporte, ASan/UBSan.
- RTU/ASCII/TCP: loopback, límites, errores CRC/LRC, timeouts, broadcast.
- CONF §9: Unit ID 255, primera/última dirección, bloques y excepciones.
- Fuzzing: 5k PDU + 5k flujos RTU.
- Interoperabilidad: servidor POSIX + cliente Python externo.
- AVR: RTU/ASCII servidor y cliente dentro de 2 KB, presupuesto en CI.

El detalle completo está en [`../TEST_MATRIX.md`](../TEST_MATRIX.md).
