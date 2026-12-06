# Cobertura del protocolo Modbus

Referencia: MODBUS Application Protocol V1.1b3, MODBUS over Serial Line V1.02 y
MODBUS Messaging on TCP/IP V1.0b, en `docs/modbus/`.

## Servidor

| FC | Función | Implementación |
|---|---|---|
| 0x01 | Leer bobinas | `RegisterBank` |
| 0x02 | Leer entradas discretas | `RegisterBank` |
| 0x03 | Leer holding registers | `RegisterBank` |
| 0x04 | Leer input registers | `RegisterBank` |
| 0x05 | Escribir bobina | `RegisterBank`; sólo lectura -> 03 |
| 0x06 | Escribir registro | `RegisterBank`; sólo lectura -> 03 |
| 0x07 | Leer estado de excepción | `DeviceHooks::exceptionStatus()`; sin hooks -> 01 |
| 0x08 | Diagnóstico | 0x00 eco, 0x01 restart (00 00 conserva el log, FF00 lo borra), 0x02 registro, 0x03 delimitador ASCII validado, 0x04 listen-only, 0x0A clear, 0x0B–0x12 contadores, 0x14 clear overrun; las subfunciones que no son eco exigen exactamente 5 bytes y dato 0 |
| 0x0B | Contador de eventos | estado + contador de `ServerState` |
| 0x0C | Registro de eventos | estado, contador, mensajes y hasta 64 bytes de eventos |
| 0x0F | Escribir varias bobinas | `RegisterBank`, límite 1968; sólo lectura -> 03 |
| 0x10 | Escribir varios registros | `RegisterBank`, límite 123; validación atómica |
| 0x11 | Report Server ID | `serverId()` con capacidad, `runIndicator()` y `additionalData()` en el orden de la norma |
| 0x14 | Leer file record | `readFile()`, archivo 1..0xFFFF y registro 0..0x270F |
| 0x15 | Escribir file record | todos los subpedidos se validan antes de `writeFile()`; un fallo del backend a mitad no es transaccional |
| 0x16 | Mask write | `RegisterBank`; respeta sólo lectura/validador |
| 0x17 | Leer/escribir registros | lectura ≤125 / escritura ≤121 |
| 0x18 | Leer cola FIFO | `readFifo()`, máximo 31 valores; byte count de 2 bytes |
| 0x2B/0x0E | Identificación de dispositivo | `deviceId()`, conformidad estable y omisión de objetos que no caben |

Un `Server` sin `DeviceHooks` responde `IllegalFunction` a las funciones que
dependen de hooks. Las funciones 0x0B/0x0C usan los contadores de `ServerState`.

## Cliente

| FC | Método |
|---|---|
| 0x01 | `readCoils` |
| 0x02 | `readDiscreteInputs` |
| 0x03 | `readHolding` |
| 0x04 | `readInputRegisters` |
| 0x05 | `writeCoil` |
| 0x06 | `writeSingle` |
| 0x0F | `writeCoils` |
| 0x10 | `writeHolding` |
| 0x14 | `readFileRecord`, `readFileRecords` |
| 0x15 | `writeFileRecord`, `writeFileRecords` |
| 0x16 | `maskWrite` |
| 0x17 | `readWriteHolding` |
| 0x07 | `readExceptionStatus` |
| 0x08 | `diagnostics` |
| 0x0B | `readCommEventCounter` |
| 0x0C | `readCommEventLog` |
| 0x11 | `reportServerId` |
| 0x18 | `readFifo` |
| 0x2B/0x0E | `readDeviceId`, `readDeviceIdAll` (acumula páginas) |

`requestRaw()` permite cualquier PDU personalizada. `readDeviceIdAll` sigue los
campos *more follows* / *next object* y acumula todas las páginas en el búfer del
llamador; `readDeviceId` devuelve una sola página.

## Excepciones y límites

- **01 IllegalFunction**: función desconocida o función opcional no soportada.
- **02 IllegalAddress**: registro, archivo, objeto o FIFO inexistente; archivo 0
  o registro > 0x270F.
- **03 IllegalValue**: cantidad, byte count, longitud de PDU o estructura de
  registro inválidos; escritura en bloque de sólo lectura o banco bloqueado.
- **04 ServerFailure**: fallo interno o callback; objeto de identificación que no
  cabe en una PDU.
- **06 ServerBusy**: validador de escritura que rechaza por equipo ocupado.
- PDU ≤ 253 bytes; RTU ≤ 256; TCP ≤ 260; MBAP longitud 2..254.
- FC01/02 ≤ 2000 bits; FC03/04 ≤ 125 palabras; FC0F ≤ 1968 bits;
  FC10 ≤ 123 palabras; FC17 lectura ≤ 125 / escritura ≤ 121; FC14 lectura ≤ 124
  palabras; FC15 escritura ≤ 122 palabras y datos ≤ 251 bytes; FIFO ≤ 31;
  respuesta de device ID ≤ 253. FC14/15 se compilan fuera en ATmega328P.
- FC2B/0E devuelve el mismo byte de conformidad para todos los read codes
  (APP §6.21). Un objeto de más de 244 caracteres se omite; si no cabe ninguno,
  la respuesta es excepción 04, sin bloquear los objetos siguientes.

## Transportes

- RTU y ASCII son líneas serie; 0x0B/0x0C tienen sentido ahí.
- ASCII empieza por `:` y termina con CR + delimitador final (LF por defecto);
  máximo 513 caracteres, sin transaction ids. FC08/03 cambia el delimitador
  final y se rechaza con 01 fuera de ASCII.
- ASCII exige CR antes del delimitador final; una trama terminada sólo con LF
  se rechaza. Los bytes posteriores a una trama completa se conservan para el
  siguiente `task()`, así no se pierde una segunda trama completa.
- TCP usa MBAP; el unit id se conserva para las pasarelas.
- TLS es la misma capa de PDU sobre un `Port` TLS; es experimental y no debe
  anunciarse como MODBUS/TCP Security.
- En serie, una escritura broadcast (unidad 0) se envía una vez, no se responde
  y bloquea nuevas peticiones 100 ms; las lecturas broadcast se rechazan.
- Una trama RTU completa ya almacenada mientras hay otra pendiente se conserva
  para el siguiente `task()`; dos tramas completas sin hueco t3.5 no se pueden
  separar con una UART por polling y se descartan por CRC.

### Esperas de transmisión

`task()` puede tardar lo que tarda la respuesta en salir por la UART. Las
esperas son deliberadas y ocurren dentro de `send()`:

| Espera | Dónde | Duración |
|---|---|---|
| silencio t3.5 antes de TX | `RtuPort::send` | hasta ≈4 ms a 9600; 1,75 ms por encima de 19200 |
| margen DE/RE | `RtuPort::send`, `AsciiPort::send` | 50 µs antes y 50 µs después, sólo con pin DE |
| `flush()` | ambos puertos serie | proporcional: 8 bytes ≈9 ms a 9600; 256 bytes ≈293 ms a 9600 y ≈24 ms a 115200 |

Consecuencia: no uses `delay()` en el `loop()` y mantén el bucle rápido; una
tarea bloqueante del usuario retrasa la respuesta y puede hacer que el maestro
agote su tiempo.

### Cuán lento puede ser el bucle

Desde el 2026-12-05 el receptor mide los silencios sólo cuando `task()` encuentra
el búfer de recepción **vacío**, así que el período del bucle nunca se confunde
con un hueco en la línea.  Antes de esa corrección, un bucle de más de 1,5
caracteres descartaba la trama: a 9600 bps, 1,7 ms de bucle bastaban para dejar
de responder.

El límite ahora es el **búfer de recepción de la UART**: el bucle no puede tardar
más de lo que tarda en llenarse, porque los bytes que llegan con el búfer lleno se
pierden y falla el CRC.

| Placa | Búfer RX | Fuente | A 9600 | A 115200 |
|---|---|---|---|---|
| AVR (UART de hardware y SoftwareSerial) | 64 B | `SERIAL_RX_BUFFER_SIZE` | 73 ms | 6 ms |
| ESP32 | 256 B | `_rxBufferSize(256)` en `HardwareSerial.cpp` | 293 ms | 24 ms |

Un bucle de 100 ms con tramas de 209 bytes responde 20 de 20 en la sonda del
auditor, así que el límite práctico es amplio mientras la trama entre en el búfer.
Hay dos pruebas de regresión para el caso de tramas cortas a 9600 y 115200
(`test_rtu_slow_loop_still_receives_*`); la sonda es
`audits/auditoria8-probes.cpp`.

Un sketch que necesite más margen tiene tres opciones: bajar la velocidad,
subir `SERIAL_RX_BUFFER_SIZE` o `Serial.setRxBufferSize()` antes de `begin()`, o
mantener el bucle por debajo del tiempo de llenado de la tabla.

### TTL directo: dejar RX y TX en su nivel de reposo

Un transceptor RS-485 mantiene el pin RX del controlador siempre en un nivel
definido, así que nada queda flotante.  **El TTL directo entre placas no tiene
esa pieza**: el pin receptor solo se maneja mientras la otra placa transmite, y
entre medias queda abierto.  Una línea UART descansa en ALTO, así que un pin
abierto es ruido, y el ruido es un bit de arranque espurio que se come la
cabecera de la trama.

Medido con un ESP32-S3 (maestro) por TTL directo a un STM32F411 (esclavo), 9600
8E1, una petición cada 50 ms:

| Configuración | Peticiones respondidas |
|---|---|
| ningún pin definido | **81 %** |
| pull-up en el RX del maestro | 97 % |

El esclavo nunca tuvo la culpa: respondió 1458 de 1458 peticiones mientras el
maestro daba por corruptas el 19 % de las tramas, y los bytes que faltaban eran
siempre los primeros (`01 03 04`).

Es una **opción de configuración, activa por defecto**:

```cpp
// Config.h.  Ponlo a 0 para compilar el manejo fuera.
#define MODBUS_HOLD_SERIAL_PINS_IDLE 1
```

La opción necesita saber los dos pines, así que `RtuPort` y `AsciiPort` los
aceptan:

```cpp
modbus::RtuPort port(Serial1, -1, modbus::DePolarity::ActiveHigh, 9600);
// ... en setup(), antes o después de Serial1.begin(): begin() los aplica
port.setRxPin(16);   // INPUT_PULLUP: la línea descansa en ALTO
port.setTxPin(17);   // OUTPUT, reposo en ALTO: nunca flotando
port.begin();
```

| Ajuste | Efecto |
|---|---|
| opción `1`, pines dados | RX con pull-up y TX en reposo ALTO (por defecto) |
| opción `1`, pines `-1` | nada: los pines son del driver de la UART, lo correcto con transceptor |
| opción `0` | el código se compila fuera, digan lo que digan los pines |

Los dos pines valen `-1` por defecto, así que un sketch que no los llame se
comporta igual que antes.

## Hooks

```cpp
class DeviceHooks {
  virtual Result readFile(uint16_t file, uint16_t record, uint16_t words, uint16_t* out);
  virtual Result writeFile(uint16_t file, uint16_t record, uint16_t words, const uint16_t* in);
  virtual Result readFifo(uint16_t address, uint16_t* out, uint16_t& count);
  virtual uint8_t exceptionStatus();
  virtual Result diagnostics(uint16_t subfunction, uint16_t data, uint16_t& out);
  virtual Result serverId(uint8_t* out, uint16_t capacity, uint16_t& length);
  virtual uint8_t runIndicator();
  virtual Result additionalData(uint8_t* out, uint16_t capacity, uint16_t& length);
  virtual const char* deviceId(uint8_t objectId);
  virtual uint8_t deviceIdConformity();
};
```

Los hooks mantienen archivos, FIFOs, contadores e identidad fuera del núcleo,
mientras el analizador de function codes sigue completo y auditable en un solo
archivo (`src/modbus/core/Pdu.cpp`).
