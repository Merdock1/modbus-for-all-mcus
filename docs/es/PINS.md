# Pines serie por plataforma

Qué UART y qué pines usar para Modbus en cada placa soportada. Todo lo que sigue
se comprobó en hardware real el 2026-12-05, salvo donde la fila diga lo
contrario.

## La regla

Modbus RTU necesita una UART por hardware. Cada placa tiene una UART de
"consola", normalmente la que va al puente USB; déjala para los logs y dale a
Modbus otra. Cuando la placa solo tiene una UART, la consola y el bus deben
compartirla y no se pueden imprimir logs mientras el bus está funcionando.

Cruza las líneas y comparte la masa:

```
placa A TX ──▶ placa B RX
placa A RX ◀── placa B TX
GND ─────────────── GND
```

Los números GPIO son de la familia ESP32; `PA2` es el pin 2 del puerto A del
STM32.

## Arduino Nano / Uno (ATmega328P)

| Uso | Pines | Objeto |
|---|---|---|
| Modbus (puente USB) | D0 = RX, D1 = TX | `Serial` |
| Modbus (segundo puerto) | D2 = RX, D3 = TX | `SoftwareSerial` |

- Una sola UART por hardware. D0/D1 es esa, y además es la consola USB, así que
  logs y Modbus no pueden compartirla.
- `SoftwareSerial` es solo 8N1: Arduino no permite paridad en un puerto
  bit-banged, y Modbus RTU pide 8E1 (u 8N2 sin paridad). Entonces todos los
  equipos de ese bus tienen que estar en 8N1: sirve para aprender
  (docs/es/GETTING_STARTED.md, A6), no para un bus real.
- Medido en un Nano: el 2026-12-12, con el módulo en D11/D8, 200 de 200 consultas
  a 9600, 19200, 38400 y 57600, y 6 fallas de 200 a 115200 ([AVR.md](AVR.md)).
  Una medición anterior, del 2026-12-05, en D2/D3 y con otro sketch, perdió 3 de
  100 a 9600 y no obtuvo nada a 57600. El resultado depende de la placa y del
  sketch; 9600 es lo seguro.
- La placa es de 5 V. No la cablees directo a una placa de 3,3 V sin un
  conversor de nivel o un transceptor RS-485.

## ESP32-WROOM-32 (DevKit V1)

| Uso | Pines | Objeto |
|---|---|---|
| Consola / logs | GPIO1 = TX0, GPIO3 = RX0 | `Serial` (puente USB) |
| Modbus | GPIO16 = RX, GPIO17 = TX | `Serial1` o `begin(baud, config, rx, tx)` |

- Los ejemplos usan GPIO18 = RX y GPIO17 = TX, porque las placas con PSRAM (WROVER,
  ESP32-CAM) ocupan el GPIO16; los dos son `#ifndef MB_RX` / `MB_TX`, así que se pueden
  cambiar.
- La UART1 está libre y se puede enrutar a cualquier GPIO. GPIO16/17 es el par
  habitual y el que se midió aquí.
- Evita GPIO6 a GPIO11 (flash), GPIO0 (boot), GPIO2, GPIO12 y GPIO15
  (strapping) y GPIO34 a GPIO39 (solo entrada).
- `EasyRtuSlave::begin(baud, config, rxPin, txPin)` se verificó en esta placa
  (E7-1): el servidor respondió correctamente a FC01, FC03, FC05, FC04, FC06 y
  FC11, y rechazó un coil no mapeado con excepción 02.
- Lógica de 3,3 V.

## ESP32-S3 (DevKit / WROOM-1)

| Uso | Pines | Objeto |
|---|---|---|
| Consola / logs (puerto `COM`) | GPIO43 = TX0, GPIO44 = RX0 | `Serial` |
| Consola (puerto `USB`) | GPIO19 = D-, GPIO20 = D+ | USB CDC, no es una UART |
| Modbus | GPIO16 = RX, GPIO17 = TX | `Serial1` o la sobrecarga de pines |

- `TX` y `RX` de `pins_arduino.h` son GPIO43/44 en esta familia: ese es el
  puente del puerto `COM`, así que es la consola.
- El puerto `USB` es USB, no una UART; no puede llevar Modbus RTU.
- No uses GPIO26 a GPIO32 si el módulo tiene PSRAM octal, ni GPIO3, GPIO45 y
  GPIO46 (strapping).
- Verificado: configurado como maestro en GPIO16/17, leyó a un STM32F411
  esclavo 14 veces seguidas sin errores.
- Si la placa tiene los dos puertos USB, conecta solo uno: con ambos puestos
  los nombres de puerto se intercambian y la consola puede parecer muerta.

## STM32F411 (WeAct Black Pill, `blackpill_f411ce`)

| Uso | Pines | Objeto |
|---|---|---|
| Consola / logs | USB CDC | `Serial` |
| Modbus | **A2 = TX (PA2), A3 = RX (PA3)** | `Serial2` |
| Modbus (alternativa) | PA9 = TX, PA10 = RX | `Serial1` |
| Modbus (alternativa) | PC6 = TX, PC7 = RX | `Serial6` |

- El F411CE tiene tres USART, no seis: `Serial1`, `Serial2` y `Serial6`. No hay
  `Serial3`, `Serial4` ni `Serial5` en este chip.
- El núcleo Arduino de STM32 **no** instancia `Serial2` salvo que la compilación
  defina `HAVE_HWSERIAL2`. Sin eso el enlace falla con
  `undefined reference to 'Serial2'`. Añade a `platformio.ini`:

  ```ini
  build_flags =
      -DUSBCON -DUSBD_USE_CDC
      -DHAVE_HWSERIAL1 -DHAVE_HWSERIAL2 -DHAVE_HWSERIAL6
      -DPIN_SERIAL2_RX=PA3 -DPIN_SERIAL2_TX=PA2
  ```

- **No uses PA9 para Modbus** mientras uses el USB: en esta placa PA9 también
  controla la alimentación del USB.
- `SERIAL_8E1` vale **1041** en STM32, más ancho que 8 bits. La librería recibía
  el formato en un `uint8_t`, que lo truncaba a 17 (un valor inválido). Desde el
  2026-12-05 el parámetro es `uint32_t` en `Port::configureSerial`,
  `Server::begin`, `Client::begin` y la capa fácil.
- **Carga.** El DFU por el USB de la placa funciona cuando la placa entra de
  verdad en DFU: mantén **BOOT0**, pulsa **NRST**, suelta BOOT0 y lanza
  `pio run -t upload` con `upload_protocol = dfu`.  Medido en este clon: el
  dispositivo DFU aparece, pero una placa enchufada a un hub con poca
  alimentación desaparece con `device descriptor read/64, error -71`;
  conectarla directa al PC lo resolvió.  Un ST-Link V2 por SWD (SWDIO = A13,
  SWCLK = A14, GND común) también sirve, pero solo hace falta cuando falla el
  USB; las dos placas no deben alimentarse desde dos fuentes a la vez.
- Lógica de 3,3 V. Nunca lo cablees directo a una placa de 5 V.

## ESP8266 (NodeMCU)

| Uso | Pines | Objeto |
|---|---|---|
| Consola / logs | GPIO1 = TX, GPIO3 = RX | `Serial` |
| Modbus | GPIO1/GPIO3 | `Serial` (pero entonces no hay consola) |

- Una sola UART, compartida con el puente USB.
- La compilación de ESP8266 mantiene `SerialConfig` como enum de 8 bits; la
  librería convierte explícitamente el valor ensanchado.

## Combinar placas

| Enlace | ¿Directo? | Nota |
|---|---|---|
| ESP32 ↔ ESP32 | sí | ambos 3,3 V |
| ESP32 ↔ STM32 | sí | ambos 3,3 V, medido |
| ESP32 ↔ placa AVR | **no** | 5 V en el lado AVR, usa conversor o RS-485 |
| STM32 ↔ placa AVR | **no** | por el mismo motivo |

## Lo que no se verificó en hardware

- Los transceptores RS-485 y la conmutación `DePolarity`: la librería se probó
  solo con enlaces UART directos; no se conectó ningún MAX485.
- TLS: la librería no tiene servidor TLS para ESP32, así que haría falta un PC o
  un ESP8266 como contraparte.
- Todo lo demás listado arriba se midió en las placas que nombra cada sección.

## Cableado del transceptor RS-485 (MAX485 y similares)

Un MAX485 tiene cuatro pines lógicos del lado del MCU: `RO` (salida del receptor, al RX
del MCU), `DI` (entrada del driver, desde el TX del MCU), `DE` (habilitación del driver,
activo alto) y `RE` (habilitación del receptor, activo bajo).  Los módulos se diferencian
en cuánto de eso sacan.

| Módulo | Qué cablear | Qué hace el sketch |
|---|---|---|
| Auto-dirección (la mayoría de los baratos) | `RO` -> RX, `DI` -> TX, VCC, GND. Sin pin de dirección. | `RtuPort(serial, -1, ...)` |
| Manual, `DE` y `RE` puenteados en la placa | `RO`, `DI`, y el único pin de dirección | `RtuPort(serial, dePin, ...)` |
| Manual, `DE` y `RE` separados | `RO`, `DI`, `DE` y `RE` | `RtuPort(serial, dePin, ...)` y luego `setReceiverEnablePin(rePin, false)` |

El último caso es el que atrapa: con `RE` flotando el receptor puede quedar apagado, y el
puerto no oye absolutamente nada aunque transmita bien.  `setReceiverEnablePin` mueve las
dos líneas juntas: transmitir activa `DE` y libera `RE`, y recibir hace lo contrario.

```cpp
SoftwareSerial bus(A2, A3);                       // RO en A2, DI en A3
modbus::RtuPort port(bus, 9, modbus::DePolarity::ActiveHigh, 9600);  // DE = D9
port.setReceiverEnablePin(10, false);             // RE = D10, activo bajo
```

`setReceiverEnablePin` existe en `RtuPort`.  `AsciiPort` todavía no lo tiene, así que un
enlace ASCII con `RE` separado sigue necesitando puentear los dos pines en hardware, y la
capa fácil (`ModbusRtuSlave`, `ModbusRtuMaster`) no expone el puerto, así que tampoco
puede configurarlo: usa `RtuPort` directamente si lo necesitas.

**Medido en el banco** el 2026-12-08 (Nano, MAX485 con `DE` en D9 y `RE` en D10, 9600 8N1): la batería
del auditor pasa 51 de 51 y un soak de 500 de 500.
