# Estado — candidato del núcleo

Alcance completado: **RTU, ASCII y TCP** servidor/cliente, gateway y agregador,
desde ATmega328P (Nano/Uno) hasta ESP32. TLS es experimental y no forma parte
del núcleo listo para producción.

- 65 tests host (52 core + 13 transporte), ASan/UBSan.
- 19/19 ejemplos compilan.
- AVR: servidor 1293 B / pila 273 B; cliente 1470 B / pila 39 B.
- Interoperabilidad externa con cliente Python y pymodbus 3.16.
- CI: host + AVR budget + transporte + estricto + matriz.

Pendiente: handshake TLS/OpenSSL, rol X.509, servidor TLS ESP32, pruebas de
hardware y observaciones N restantes. No declarar TLS de producción hasta que
pase el plan de `docs/TLS.md` en la placa objetivo.
