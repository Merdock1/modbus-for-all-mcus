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
| 0x05 | Escribir bobina | `RegisterBank`; sólo lectura -> 02 |
| 0x06 | Escribir registro | `RegisterBank`; sólo lectura -> 02 |
| 0x07 | Leer estado de excepción | `DeviceHooks::exceptionStatus()`; sin hooks -> 01 |
| 0x08 | Diagnóstico | 0x00 eco, 0x01 restart (00 00 conserva el log, FF00 lo borra), 0x02 registro, 0x03 delimitador ASCII validado, 0x04 listen-only, 0x0A clear, 0x0B–0x12 contadores, 0x14 clear overrun; las subfunciones que no son eco exigen exactamente 5 bytes y dato 0 |
| 0x0B | Contador de eventos | estado + contador de `ServerState` |
| 0x0C | Registro de eventos | estado, contador, mensajes y hasta 64 bytes de eventos |
| 0x0F | Escribir varias bobinas | `RegisterBank`, límite 1968; sólo lectura -> 02 |
| 0x10 | Escribir varios registros | `RegisterBank`, límite 123; validación atómica |
| 0x11 | Report Server ID | `serverId()` con capacidad, `runIndicator()` y `additionalData()` en el orden de la norma |
| 0x14 | Leer file record | `readFile()`, archivo 1..0xFFFF y registro 0..0x270F; un tipo de referencia distinto de 6 es excepción 02 (APP, figura 24) |
| 0x15 | Escribir file record | todos los subpedidos se validan antes de `writeFile()`; un tipo de referencia distinto de 6 es excepción 02 (APP, figura 25); un fallo del backend a mitad no es transaccional |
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
  o registro > 0x270F; escritura en bloque de sólo lectura o banco bloqueado.
- **03 IllegalValue**: cantidad, byte count, longitud de PDU o estructura de
  registro inválidos.
- **04 ServerFailure**: fallo interno o callback; objeto de identificación que no
  cabe en una PDU.
- **06 ServerBusy**: equipo ocupado, reintentar más tarde (por ejemplo, un validador
  de escritura mientras el equipo está ocupado).
- PDU ≤ 253 bytes; RTU ≤ 256; TCP ≤ 260; MBAP longitud 2..254.
- FC01/02 ≤ 2000 bits; FC03/04 ≤ 125 palabras; FC0F ≤ 1968 bits;
  FC10 ≤ 123 palabras; FC17 lectura ≤ 125 / escritura ≤ 121; FC14 lectura ≤ 124
  palabras; FC15 escritura ≤ 122 palabras y datos ≤ 251 bytes; FIFO ≤ 31;
  respuesta de device ID ≤ 253. FC14/15 se compilan fuera en ATmega328P.
- FC2B/0E devuelve el mismo byte de conformidad para todos los read codes
  (APP §6.21). Un objeto de más de 244 caracteres se omite; si no cabe ninguno,
  la respuesta es excepción 04, sin bloquear los objetos siguientes. En acceso
  por flujo (read codes 01-03) un Object Id que no coincide con ningún objeto
  conocido reinicia en el objeto 0, y un read code por encima del nivel de
  conformidad se responde al nivel real; en acceso individual (04) un objeto
  desconocido da excepción 02. `deviceIdConformity()` por defecto sigue los
  objetos que devuelve `deviceId()` (0x83 si hay alguno 0x80-0xFF, si no 0x82
  si hay alguno 0x03-0x06, si no 0x81). Los objetos 0x00-0x02 son
  obligatorios: la aplicación tiene que devolverlos.

## Transportes

- RTU y ASCII son líneas serie; 0x0B/0x0C tienen sentido ahí.
- ASCII empieza por `:` y termina con CR + delimitador final (LF por defecto);
  máximo 513 caracteres, sin transaction ids. FC08/03 cambia el delimitador
  final y se rechaza con 01 fuera de ASCII.
- ASCII exige CR antes del delimitador final; una trama terminada sólo con LF
  se rechaza. Los bytes posteriores a una trama completa se conservan para el
  siguiente `task()`, así no se pierde una segunda trama completa.
- El límite entre caracteres ASCII (1 s, Serial Line V1.02, 2.5.2.1) se mide entre
  llamadas a `task()` que ven caracteres nuevos: un `Stream` genérico no da la hora
  de llegada, así que una pausa ocurrida mientras el sketch estaba ocupado, con los
  caracteres siguientes ya en el búfer, no se puede ver.  Llamá a `task()` seguido.
- El tiempo de espera de respuesta (Serial Line V1.02, 2.4.1) empieza cuando
  `send()` vuelve.  Con `MODBUS_RTU_BACKGROUND_TX=1` eso es antes de que la trama
  termine de salir, así que el tiempo también cubre la transmisión (unos 290 ms para
  253 bytes a 9600).
- TCP usa MBAP; el unit id se conserva para las pasarelas.
- TLS es la misma capa de PDU sobre un `Port` TLS; es experimental y no debe
  anunciarse como MODBUS/TCP Security.
- FC07, FC08, FC0B, FC0C y FC11 (decimal 7, 8, 11, 12 y 17) están marcadas
  "Serial Line only" en MODBUS Application Protocol V1.1b3 (6.7-6.10, 6.13). Un
  servidor al que se llega por TCP contesta FC07, FC0B, FC0C y FC11 con la
  excepción 01; FC08 sí se contesta, porque la especificación de pruebas de
  conformidad TCP V3.0 (sección 9) la prueba por TCP. En línea serie se
  contestan las cinco. Una pasarela TCP a RTU las reenvía a sus esclavos serie,
  y el cliente puede mandarlas, para ese caso.
- Tiempos RTU con un `Stream&` (SoftwareSerial o un puerto abierto por el
  sketch): la librería solo conoce la velocidad que recibió en el constructor o
  en `begin()`. Calcula t1.5/t3.5 con 11 bits por carácter (8E1 u 8N2, Serial
  Line V1.02, 2.5.1.1); en un Stream 8N1 el carácter real es de 10 bits, así que
  el silencio que espera es un 10 % más largo de lo necesario, lo que es seguro.
  Ve un byte cuando lo lee del búfer del Stream, así que el hueco se mide con la
  resolución de las llamadas a `task()` (ver "Cuán lento puede ser el bucle").
- En serie, una escritura broadcast (unidad 0) se envía una vez, no se responde
  y bloquea nuevas peticiones 100 ms; las lecturas broadcast se rechazan. El
  servidor ejecuta un broadcast solo si es una escritura (FC05/06/0F/10/15/16;
  Serial Line V1.02, 2.1: los broadcast "son necesariamente órdenes de
  escritura"); cualquier otro, FC17 y FC08 incluidos, se ignora. Los 100 ms se
  cuentan desde el fin de la emisión (`send()` vacía la UART; con
  `MODBUS_RTU_BACKGROUND_TX=1` un broadcast sigue por el camino bloqueante).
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

### Transmisión en segundo plano (opcional, apagada por defecto)

Opción de compilación `MODBUS_RTU_BACKGROUND_TX=1` (en `build_flags`, como los
demás interruptores `MODBUS_*`; un `#define` en el sketch se rechaza al enlazar).
Con ella, `RtuPort::send()` deja la trama en el búfer del UART y vuelve, y
`task()` suelta el pin de habilitación del driver cuando la trama salió; el
`loop()` sigue corriendo mientras tanto (a 9600, una respuesta de 125 registros
son unos 270 ms en la línea).

- El driver queda activo hasta que sale el último bit de parada (MODBUS over
  Serial Line V1.02, 2.5.1.1). Se suelta cuando se cumplen **las dos**: pasó el
  tiempo de la trama (11 bits por carácter: 8E1, 8O1 u 8N2, más un carácter) y
  el búfer del UART se vio vacío durante dos caracteres. La primera cubre un
  búfer que no muestra el FIFO de hardware; la segunda, un error de baudios.
- La trama sale en segundo plano solo si la ADU entera entra de una vez en el
  búfer libre del UART, así sale como un flujo continuo (sin huecos > t1.5). Una
  trama más grande, o un puerto que no informa espacio libre
  (`availableForWrite()`, por ejemplo SoftwareSerial), se manda bloqueando,
  como con 0. En un `HardwareSerial` de AVR el búfer es de 63 bytes; en un ESP32
  sin ring buffer de transmisión, el FIFO de 128 bytes.
- Una trama a la vez: un `send()` mientras la anterior sale espera a que termine
  y a t3.5. No se recibe nada mientras se transmite.
- El driver se suelta hasta unos dos caracteres más un período de `loop()`
  después del último bit. El otro equipo espera al menos t3.5 antes de
  contestar, así que con esto activo mantené el `loop()` por debajo de un tiempo
  de carácter (alrededor de 1 ms a 9600), o dejalo apagado.
- El cliente arranca su tiempo de espera de respuesta cuando vuelve `send()`,
  así que con esto activo ese tiempo también cubre la transmisión del pedido.
- Con un puerto 8N1 (fuera de 2.5.1) la estimación de 11 bits mantiene el driver
  un 10 % más de lo necesario: no uses este modo ahí.
- Costo: ninguno con 0 (mismo código y RAM); con 1, 13 bytes de RAM por
  `RtuPort` en un Uno.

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
(`test_rtu_slow_loop_still_receives_*`).

Un sketch que necesite más margen tiene tres opciones: bajar la velocidad,
subir `SERIAL_RX_BUFFER_SIZE` o `Serial.setRxBufferSize()` antes de `begin()`, o
mantener el bucle por debajo del tiempo de llenado de la tabla.

### TTL directo: la librería nunca toca los pines del UART

`RtuPort` y `AsciiPort` no configuran **ningún pin de la línea serie**.  Es
deliberado.  `pinMode()` sobre un pin que un UART está usando lo desconecta del
periférico: en ESP32 el pin sale de la matriz GPIO y la línea queda muda; en STM32
sale de la función alternativa y el receptor deja de ver nada.

Medido con un ESP32-S3 por TTL directo a un STM32F411 a 9600 8E1:

| Configuración | Resultado |
|---|---|
| `pinMode(rx, INPUT_PULLUP)` dentro de `begin()` | **0 de 198** peticiones respondidas |
| sin tocar ningún pin | **1000 de 1000** |

Un transceptor RS-485 maneja los pines del controlador siempre, así que con él no
hay nada que hacer; una línea TTL directa necesita que los pines queden
exactamente como los dejó el UART.  Si una placa necesita un pull-up en una línea
que no comparte con un periférico, lo pone el sketch, no la librería.



## Clones y el interruptor de RAM pequeña

`Config.h` decide si los grupos de funciones opcionales (ficheros, identificación
de dispositivo, diagnósticos) se compilan dentro.  Antes decidía por **nombre de
chip**:

```c
#if defined(__AVR_ATmega328P__) || defined(__AVR_ATmega168__)
```

Eso está mal para los clones.  Un **LGT8F328P** tiene los mismos 2 KB de RAM que un
ATmega328P, pero su core no define `__AVR_ATmega328P__`, así que las protecciones de
RAM pequeña no se aplicaban y `MODBUS_ENABLE_FILE_RECORDS` seguía activo en una
placa que no puede pagarlo.  Encontrado en una placa WAVGAT/MiniEVB el 2026-12-08.

Ahora se le pregunta al compilador cuánta RAM hay:

```c
#if defined(__AVR__) && defined(RAMEND) && defined(RAMSTART)
  #define MODBUS_SMALL_RAM ((RAMEND - RAMSTART) <= 2048)
#elif defined(__AVR__)
  #define MODBUS_SMALL_RAM 1
#else
  #define MODBUS_SMALL_RAM 0   // no es AVR: juego completo de funciones
#endif
```

| Placa | RAM | `MODBUS_SMALL_RAM` | Ficheros |
|---|---|---|---|
| ATmega328P (Nano, Uno) | 2 KB | 1 | apagado |
| ATmega168 | 1 KB | 1 | apagado |
| **LGT8F328P** (clon) | 2 KB | **1** | **apagado** |
| ESP32, ESP8266, STM32 | >= 32 KB | 0 | activo |

Las dos configuraciones están verificadas compilando el mismo sketch para
`atmelavr` y para `lgt8fx`: en las dos `MODBUS_SMALL_RAM` vale 1 y
`MODBUS_ENABLE_FILE_RECORDS` vale 0.  En un Nano genuino no cambia nada: el
presupuesto AVR fue el mismo en las dos compilaciones (cifras de ese día; las actuales están en `docs/es/STATUS.md`).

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

### Velocidad contra caudal, medido

Mismo firmware, una imagen por velocidad, bucle ajustado sin ventana artificial, cuatro
segundos por velocidad.  La placa bajo prueba es la única variable.

| Baudios | STM32F411, 9600 8E1 | Arduino Nano, SoftwareSerial 8N1 |
|---|---|---|
| 9600 | 29,2 pet/s, mediana 26,38 ms | 40,4 pet/s, mediana 24,38 ms |
| 19200 | 67,5 pet/s, mediana 14,55 ms | 73,1 pet/s, mediana 13,50 ms |
| 38400 | 105,0 pet/s, mediana 9,38 ms | 112,0 pet/s, mediana 7,46 ms |
| 57600 | 111,5 pet/s, mediana 7,71 ms | - |
| 115200 | **162,1 pet/s, mediana 6,06 ms** | - |

Subir la velocidad es la optimización más grande disponible y no cuesta código: **5,5x**
de 9600 a 115200 en el F411, **2,8x** de 9600 a 38400 en el Nano.  Por encima de 19200 el
silencio t3.5 deja de encogerse, y por eso la ganancia se aplana entre 38400 y 57600.

Los 1-3 errores por corrida no son de la placa: una pasarela estaba consultando el mismo
par de cables, así que son colisiones, contadas y explicadas en
el banco los contó el 2026-12-08 y todos coincidieron con una trama mandada por la pasarela.

El F411 es más lento que el Nano a la misma velocidad, y la razón está en su sketch:
muestrea cuatro canales de ADC en cada pasada, 222 us cada uno, trabajo que el servidor
del Nano no hace.  El tiempo de Modbus no es el único coste en un nodo real.
