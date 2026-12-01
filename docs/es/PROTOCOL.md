# Cobertura del protocolo Modbus

Referencia: MODBUS Application Protocol V1.1b3, MODBUS over Serial Line V1.02
y MODBUS Messaging on TCP/IP V1.0b, en `docs/modbus/`.

## Servidor

| FC | Función | Implementación |
|---|---|---|
| 01/02/03/04 | coils, discrete inputs, holding, input | `RegisterBank` |
| 05/06 | escritura simple | `RegisterBank` |
| 07 | exception status | `DeviceHooks` |
| 08 | diagnóstico | echo, restart, listen-only, contadores 0B–12, clear |
| 0B/0C | eventos | contadores y log de 64 bytes |
| 0F/10 | escritura múltiple | límites 1968 bits / 123 registros |
| 11 | server ID | `DeviceHooks` |
| 14/15 | file records | hasta 124 lectura / 122 escritura |
| 16/17 | mask y read/write | FC17: 125 lectura / 121 escritura |
| 18 | FIFO | hasta 31 valores, byte count de 2 bytes |
| 2B/0E | device ID | básico/regular/extendido/específico, paginación |

## Cliente

Métodos de alto nivel para 01, 02, 03, 04, 05, 06, 0F, 10, 14, 15, 16, 17,
07, 08, 0B, 0C, 11, 18 y 2B/0E. `requestRaw` permite cualquier PDU.

## Límites

PDU ≤ 253; RTU ≤ 256; TCP ≤ 260; ASCII ≤ 513 caracteres. En ATmega328P se
compilan fuera FC14/15 y el banco por defecto es de 32 registros.

## Transportes

- RTU: CRC-16, t3.5.
- ASCII: `:` + hexadecimal + LRC + CRLF.
- TCP: MBAP.
- TLS: cliente ESP32/ESP8266 y servidor ESP8266 BearSSL; servidor ESP32
  pendiente.
