# El banco: placas, cableado y cómo reproducir una corrida

Cómo es el hardware en la máquina de pruebas, para que cualquier medición de este
repositorio se pueda repetir o discutir.  Las mediciones están en
`scripts/hw/README.md`; este archivo es el montaje.

## Placas

| Placa | MCU | Interfaz Modbus | Consola |
|---|---|---|---|
| Arduino Nano | ATmega328P, 2 KB de RAM | UART de hardware D0/D1 **o** SoftwareSerial D2/D3 | el puente USB (CH340) |
| ESP32-WROOM-32 | Xtensa LX6 | UART1, GPIO18 (RX) / GPIO17 (TX) | CP2102 por USB, `Serial` |
| ESP32-S3 DevKitC-1 | Xtensa LX7 | UART1, GPIO18/17, detrás de un transceptor RS-485 | el puerto CH340 "COM" |
| STM32F411 Black Pill | Cortex-M4, 128 KB de RAM | Serial2, A2 (TX) / A3 (RX) | USB CDC |

El banco usa transceptores **XY-K485**: conmutan la dirección solos, así que los
sketches pasan `dePin = -1`.  Un MAX485 clásico con pin DE no forma parte de este
montaje y sigue sin probarse.

## Cableado

El S3 y el F411 están cableados **TTL con TTL, sin transceptor RS-485 en medio**
(medido el 2026-12-06: 1000 de 1000 peticiones).  Un par RS-485 también sirve; lo
que importa son los tres cables que usa hoy el banco.

```
ESP32-S3 (pasarela o maestro)        STM32F411 (esclavo)
  GPIO17 (TX)  ───────────────────▶  A3 (RX)
  GPIO18 (RX)  ◀───────────────────  A2 (TX)
  GND          ────────────────────  GND          <- imprescindible
  WiFi :502 ◀── the PC
```

Cruce de TX/RX y **masa común**; sin la masa no llega nada y el receptor ve ruido.
Las dos placas son de 3.3 V, así que no hace falta adaptar niveles.

Arduino Nano + MAX485 (esclavo, driver enable manual, medido el 2026-12-08)
  MAX485 DI ──▶ D8    DE ──▶ D9    RE ──▶ D10    RO ──▶ D11
  A/B ──▶ adaptador USB-RS485 A/B      GND ── GND
  9600 8N1: SoftwareSerial no puede con paridad en AVR.
  `RtuPort::setReceiverEnablePin(10)` mueve RE junto con DE, así que no hay que
  puentear los pines a mano.  La placa del banco es un clon LGT8F328P con Optiboot
  a 115200 (atmelavr/nanoatmega328new), no el bootloader LGT8F.

ESP32-WROOM (esclavo)
  GPIO17 (TX) ──▶ RX del adaptador   GPIO18 (RX) ◀── TX del adaptador  GND ── GND
