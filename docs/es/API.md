# Referencia de API — 5.0.0-beta.3

Todos los tipos públicos están en `namespace modbus`. Incluye
`modbus/Modbus.h` para núcleo y servicios, y el encabezado del transporte que
uses (`modbus/RtuPort.h`, `modbus/AsciiPort.h`, `modbus/TcpPort.h`,
`modbus/TlsPort.h`). `ModbusForAllMCUs.h` incluye núcleo y servicios.

## Registros con nombre

Los registros son arreglos del sketch. Nómbralos con un `enum` dentro de un
`namespace` por área y enlaza referencias C++ para que el `loop()` se lea como la
aplicación. Las referencias cuestan **0 bytes** en AVR; un `modbus::Coil` cuesta
2 bytes.

```cpp
namespace HR   { enum : uint16_t { AnalogIn, Seconds, Setpoint, Count }; }
namespace COIL { enum : uint16_t { Led, Alarm, Count }; }

uint16_t holdingValues[HR::Count];
uint16_t coilValues[COIL::Count];

uint16_t& analogIn = holdingValues[HR::AnalogIn];   // declarar tras el arreglo
modbus::Coil led(coilValues[COIL::Led]);            // se usa como bool

void loop() {
    server.task();
    analogIn = analogRead(A0);                     // sketch -> maestro
    digitalWrite(LED_BUILTIN, led ? HIGH : LOW);   // maestro -> sketch
}
```

- Las direcciones empiezan en 0: el primer nombre de un área es la dirección 0.
- Con un bloque que empieza en otra dirección, el nombre es la posición dentro
  del bloque y la dirección Modbus es `inicio + nombre`.
- Una referencia o un `Coil` se enlazan a un elemento de un arreglo del sketch.
  Si el banco es dueño del almacenamiento (`StaticBank`), usa
  `uint16_t& x = *bank.pointer(modbus::holding(2));`.
- No existen clases `HoldingRef`/`CoilRef` a propósito: cuestan memoria y buscan
  la dirección en cada acceso.

## Capa fácil

`#include <ModbusEasy.h>` envuelve el caso serie en dos objetos. No añade lógica
de protocolo: cada llamada termina en `RegisterBank`, `RtuPort`, `Server`,
`Client` o `PollTable`.

```cpp
enum : uint16_t { ANALOG_IN, SETPOINT, TOTAL };
uint16_t reg[TOTAL];
ModbusRtuSlave slave(Serial, 1);

void setup() { slave.holding(0, reg, TOTAL); slave.begin(9600); }
void loop()  { slave.task(); reg[ANALOG_IN] = analogRead(A0); }
```

| `ModbusRtuSlave` | Significado |
|---|---|
| `ModbusRtuSlave(HardwareSerial&, uint8_t id, int16_t dePin = -1)` | Dueño de UART, puerto, banco y servidor |
| `ModbusRtuSlave(Stream&, uint8_t id, uint32_t baud, int16_t dePin = -1)` | Stream abierto por el sketch |
| `holding(first, values, count)` | Mapa FC03/06/10/17 |
| `coils(first, values, count)` | Mapa FC01/05/0F |
| `inputs(...)` / `discretes(...)` | FC04 / FC02, sólo lectura para el maestro |
| `begin(baud = 9600, config = SERIAL_8E1)` | Configura la UART y arranca; `false` con dirección inválida.  `config` es `uint32_t`: en STM32 `SERIAL_8E1` vale 1041 |
| `begin(baud, config, rxPin, txPin)` | Solo ESP32: igual, en los pines indicados |
| `task()` | Atiende el bus; nunca le pongas `delay()` alrededor |
| `errorCount()` | Errores CRC y de framing vistos en el bus |
| `onWrite(callback)` | Una vez por escritura aceptada del maestro |
| `server()`, `bank()` | API completa cuando haga falta |

| `ModbusRtuMaster` | Significado |
|---|---|
| `ModbusRtuMaster(HardwareSerial&, int16_t dePin = -1, uint32_t timeoutMs = 1000)` | Dueño de UART, puerto, cliente y tabla |
| `begin(baud = 9600, config = SERIAL_8E1)` | Configura la UART y arranca la tabla |
| `begin(baud, config, rxPin, txPin)` | Solo ESP32: igual, en los pines indicados |
| `readHolding/readInputs/readCoils/readDiscretes(id, address, count, buffer, everyMs)` | Agrega una línea de sondeo y devuelve su índice o -1 |
| `writeHolding/writeCoils(id, address, count, buffer, everyMs)` | Con unidad 0 es broadcast: se envía una vez y no hay respuesta.  `ok()` quiere decir que salió de este equipo.  Mientras corren los 100 ms de turnaround, otro broadcast queda en cola (no es falla); si se pierde el enlace, ese pedido termina (`pending()` falso, `lastResult()` `ConnectionLost`) hasta el próximo `request()` |
| `request(line)` | Ejecuta esa línea apenas el bus esté libre: el único turno de una línea a pedido, un turno extra de una periódica (después sigue su período).  La respuesta llega en `ok()` / `lastResult()` |
| `pending(line)` | `true` desde `request()` hasta que llega la respuesta o vence el tiempo de ese turno; después `ok()` / `lastResult()` lo describen |
| `task()` | Completa el intercambio pendiente y arranca el siguiente; no espera respuestas |
| `ok(line)`, `fails(line)`, `lastResult(line)` | Calidad de dato por línea |
| `client()` | API completa cuando haga falta |

Reglas de sondeo: una transacción a la vez, reparto rotatorio (una línea rápida
no deja sin turno a una lenta), `everyMs = 0` es a pedido, una línea que falla
`MODBUS_EASY_SLOW_AFTER` veces seguidas se consulta como mucho cada
`MODBUS_EASY_SLOW_MS` hasta que responda (nunca se detiene) y un rechazo `Busy`
se reintenta sin contar fallo. `request()` no cuenta: las llamadas hechas antes
de que la línea salga se funden en un solo turno, y una llamada hecha mientras
la línea está en el bus agrega un turno más después. Para cada orden que tenga
que llegar al esclavo, esperá a que `pending()` sea `false` y mirá `ok()` antes
del siguiente `request()` (como hace `EasyRtuMaster`). Tamaños: `MODBUS_EASY_POLLS` líneas y
`MODBUS_EASY_BLOCKS` bloques, 4 por defecto.

> **Variante `Stream`.** El constructor de `Stream&` no guarda la UART: el
> puerto, su velocidad y sus pines son del sketch.  `begin(baud, config)` en esa
> variante registra `baud` para los tiempos de trama (t3.5, tiempo de carácter)
> y arranca el transporte; no puede cambiar la configuración de la UART, así que
> fija la velocidad y el formato en el propio `Stream`.

Cuando el sketch necesite TCP, TLS, varios puertos, pasarelas o control fino de
memoria, usa la API completa de abajo. `ModbusEasy.h` está encima y se puede
combinar.

### Pines serie y paridad

`begin(baud, config)` configura una `HardwareSerial`.  Con un `Stream&`
(`SoftwareSerial` o un puerto abierto por el sketch) la librería no puede fijar
el formato: registra la velocidad para los tiempos de trama, pero la paridad es
del sketch.  `SoftwareSerial` en AVR es siempre **8N1**, mientras que Modbus RTU
pide 8E1, u 8N2 sin paridad (8N1 queda fuera de MODBUS over Serial Line V1.02,
2.5.1), así que todos los equipos de ese bus tienen que estar en 8N1: úsalo para
aprender y para pruebas de banco, no para un bus real.  Los límites de velocidad
medidos en un Nano están en [AVR.md](AVR.md) (sin errores hasta 57600 en la última
medición).  Ver
[PINS.md](PINS.md) para los pines de cada placa.

## `modbus::Coil`

```cpp
class Coil {
    explicit constexpr Coil(uint16_t& storage);
    operator bool() const;                       // distinto de 0 es true
    Coil& operator=(bool value);                 // guarda exactamente 1 o 0
    Coil& operator=(const Coil& other);          // copia el valor
};
```

Se enlaza a su elemento al declararse, así que no puede quedar sin enlazar.
Coste: 2 B de RAM por `Coil` en AVR, nada si no se usa. Sirve para coils y
entradas discretas.

## `modbus::Text`

`toString(Result)` y `toString(Exception)` devuelven `modbus::Text`: en AVR una
cadena en flash (`F()`), en el resto `const char*`. `Serial.print(toString(r))`
funciona en todas. En AVR una variable `const char*` ya no lo acepta; usa
`modbus::Text`. No lo envuelvas en `String`: eso copia el texto a RAM.

### Arrancar un puerto TCP en ESP32

Abre el puerto de red sólo cuando la pila de red esté lista.  En ESP32, llamar a
`TcpServerPort::begin()` (directo o a través de `Gateway::begin()`) antes de que
`WiFi.status() == WL_CONNECTED` aborta en un bucle de reinicio:

```
assert failed: tcpip_send_msg_wait_sem IDF/components/lwip/lwip/src/api/tcpip.c
```

Declara el puerto como global (guarda el número de puerto), conecta el WiFi en
`setup()` y llama a `begin()` después.  Medido en una ESP32-WROOM-32
(2026-12-05).

### Cuando el esclavo de aguas arriba no responde

Un `Gateway` informa al cliente TCP la excepción **0x0B** (Gateway Target Failed
to Respond), que es lo que exige la especificación Modbus.  El gateway sigue
atendiendo a otras unidades; no se cuelga ni inventa una respuesta.  Verificado
en hardware quitando el esclavo RTU mientras un cliente TCP consultaba.

## RegisterBank

```cpp
enum class BlockAccess : uint8_t { ReadWrite, ReadOnly };

class RegisterBank {
  struct Block { Area area; uint16_t start; uint16_t* values;
                 uint16_t count; BlockAccess access; };

  RegisterBank();                                   // vacío, no se puede mapear nada
  template <size_t N> RegisterBank(Block (&blocks)[N]);   // capacidad = N, sale del arreglo
  RegisterBank(Block* blocks, uint8_t capacity);    // almacenamiento que no es un arreglo

  bool addBlock(Area, uint16_t start, uint16_t* values, uint16_t count);
  bool addBlock(Area, uint16_t start, uint16_t* values, uint16_t count,
                BlockAccess access);
  bool removeBlock(Area, uint16_t start);
  bool setBlockAccess(Area, uint16_t start, BlockAccess);

  Result checkWrite(Address, uint16_t value) const;
  bool update(Address, uint16_t value);
  bool update(Address, const uint16_t* values, uint16_t count);
  bool write(Address, uint16_t value);
  bool write(Address, const uint16_t* values, uint16_t count);
  bool read(Address, uint16_t& value) const;
  bool read(Address, uint16_t* values, uint16_t count) const;
  bool contains(Address) const;
  uint32_t count() const;
  uint8_t blockCount() const;
  void clear();

  void setReadOnly(bool);
  bool isReadOnly() const;
  typedef Result (*WriteValidator)(void*, Area, uint16_t address, uint16_t value);
  void setWriteValidator(WriteValidator, void* context = nullptr);
};
```

- Los bloques son rangos contiguos propiedad de la aplicación; `addBlock`
  rechaza solapamientos, longitud cero y rangos más allá de 0xFFFF.
- `addBlock` sin `BlockAccess` es lectura/escritura.
- `checkWrite` devuelve `IllegalAddress` si la dirección no está mapeada, si
  el bloque es de sólo lectura o si el banco está bloqueado; si no, el
  resultado del validador.
- `write` devuelve `false` para direcciones no mapeadas, de sólo lectura o con
  el banco bloqueado; no ejecuta el validador (lo hace la capa PDU).
- `update` es la vía de actualización del propietario: valida el rango mapeado
  pero ignora bloques de sólo lectura, el bloqueo global y el validador remoto.
  Permite que `Aggregator` refresque un mapa publicado de sólo lectura; las
  escrituras remotas siguen usando `write`/la política PDU.
- `read`/`write`/`update` multiregistro rechazan rangos que cruzan 0xFFFF;
  `count()` es `uint32_t`, por lo que bancos de más de 65535 palabras informan
  el total correcto.
- `StaticBank<N, B=16>` guarda `N` valores y hasta `B` bloques:

```cpp
modbus::StaticBank<32, 4> bank;
bank.add(modbus::holding(0), 0, 32);
bank.add(modbus::holding(100), 0, 4, modbus::BlockAccess::ReadOnly);
```

## Server

```cpp
struct RequestInfo { uint8_t unit, function; uint16_t address; };
struct ServerStats { uint32_t requests, responses, exceptions, ignored; };

Server(Port&, RegisterBank&, uint8_t unit = 1, DeviceHooks* = nullptr);
bool begin();
bool begin(uint32_t baud, uint8_t config);  // configura un HardwareSerial
void task();
bool setUnit(uint8_t);  // serie: solo 1..247; TCP: 0 = cualquier unidad
void setHooks(DeviceHooks*);

void onError(ErrorCallback, void* context = nullptr);
void onAuthorize(AuthorizeCallback, void* context = nullptr);
void onAuthorizePeer(AuthorizePeerCallback, void* context = nullptr);
void onAuthorizeRequest(AuthorizeRequestCallback, void* context = nullptr);

const ServerStats& stats() const;
const ServerState& state() const;
const PortStats& portStats() const;
RegisterBank& bank();
```

`begin()` rechaza la unidad 0 (y >247) en línea serie. El servidor queda
**bloqueado hasta un begin correcto**: `task()` antes de `begin()` no hace nada,
y un begin rechazado lo mantiene bloqueado. `begin(baud, config)` está disponible cuando el puerto posee
un `HardwareSerial`; en ESP32 pasa los pines a `Serial1.begin()` y llama luego a
`server.begin()`.

La autorización se ejecuta antes de `Pdu::process`; si deniega, responde
excepción 01 (y calla en broadcast). `onAuthorizePeer` recibe `PeerInfo`; el
nuevo `onAuthorizeRequest` recibe el rango completo:

```cpp
struct AuthRequest {
    uint8_t function;
    bool isWrite;
    bool hasAddress;
    uint16_t readAddress, readCount;
    uint16_t writeAddress, writeCount;
};
```

Para FC17 los hooks antiguos se llaman dos veces (rango de lectura y de
escritura) y ambos deben autorizar. Las funciones sin dirección de registro
tienen `hasAddress=false` y reciben 0 en el hook antiguo. `onAuthorizeRequest`
tiene prioridad si está instalado.

> **Aviso de seguridad.**  `onAuthorize` y `onAuthorizePeer` reciben solo la
> *primera* dirección de la petición, nunca la cantidad.  Una política escrita
> con ellos («a partir del registro 100, solo lectura») se puede eludir pidiendo
> la dirección 99 con una cantidad que llegue hasta 100..108.  Se mantienen por
> compatibilidad; para control de acceso por rangos usa `onAuthorizeRequest`,
> que recibe `readAddress/readCount` y `writeAddress/writeCount`.

```cpp
struct PeerInfo {
    char address[16];  // IPv4 en texto, vacío si no se conoce
    uint16_t port;
    uint8_t connection; // slot del transporte
    bool secure;        // TLS
    uint8_t role;       // definido por la aplicación
};
```

Los puertos serie dejan `PeerInfo` a cero y `Port::peerInfo` devuelve `false`.
TCP/TLS rellenan IPv4/puerto/slot; el rol TLS lo asigna el sketch tras validar
el certificado.

Un bloque de sólo lectura o `bank.setReadOnly(true)` responde excepción 02:
para una escritura, esa dirección "no es una dirección permitida" (APP V1.1b3,
sección 7). La excepción 03 queda para una petición mal formada; la misma
sección aclara que no significa que un valor enviado para guardar esté fuera de
lo que espera la aplicación. Las escrituras múltiples se validan antes de
cambiar cualquier valor.

`WriteValidator` devuelve cualquier `Result` y el servidor lo manda tal cual. El
protocolo no tiene excepción para "valor rechazado por una regla de la
aplicación": 04 es un fallo irrecuperable y 06 significa ocupado, reintentar
más tarde. Devolvé 06 solo cuando el equipo de verdad está ocupado un rato y 04
solo ante un fallo real. Para rechazar un valor por una regla, aceptá la
escritura e informá el rechazo en un registro de estado que lea el maestro, o
acotá el valor en la aplicación.

### Aviso de escritura del maestro (`onWrite`)

```cpp
#if MODBUS_ENABLE_ON_WRITE  // por defecto 1
typedef void (*WriteCallback)(void* context, Area area, uint16_t address,
                              uint16_t count);
void onWrite(WriteCallback callback, void* context = nullptr);
#endif
```

Se ejecuta una vez por escritura aceptada, después de enviar la respuesta:

| FC | área | dirección / cantidad |
|---|---|---|
| 05, 0F | `Area::Coil` | primera bobina / 1 o cantidad |
| 06, 10, 16 | `Area::Holding` | primer registro / 1 o cantidad |
| 17 | `Area::Holding` | rango de **escritura** (no el de lectura) |

**No** se llama en peticiones rechazadas (excepción/autorización), FC15,
listen-only, `bank.write()`, `bank.update()` ni actualizaciones del Aggregator.
Sí se llama en broadcast y aunque el maestro escriba el mismo valor. El
callback corre dentro de `server.task()` después de la respuesta; debe ser
breve, no llamar a `server.task()` y puede leer/modificar el banco.

Con `MODBUS_ENABLE_ON_WRITE=0` se compilan fuera callback, puntero, contexto y
llamada; `Server::onWrite` deja de existir (error de compilación si se usa) y
RAM/flash vuelven al valor anterior. El coste medido y las macros de build están
en [`AVR.md`](AVR.md).

## Client

```cpp
typedef void (*Callback)(void* context, Result, const Frame& response);

Client(Port&, Clock clock, uint32_t timeoutMs = 1000);
bool begin();
bool begin(uint32_t baud, uint8_t config);
void task();

void setTimeout(uint32_t);
void setNextTimeout(uint32_t);  // una petición; 0 restaura el valor por defecto
bool isSerialLine() const;

uint16_t requestRaw(const Frame&, Callback, void* = nullptr);
bool readHolding(...); bool readInputRegisters(...);
bool readCoils(...); bool readDiscreteInputs(...);
bool writeSingle(...); bool writeCoil(...);
bool writeCoils(...); bool writeHolding(...);
bool maskWrite(...); bool readWriteHolding(...);
bool readFileRecord(...); bool writeFileRecord(...);
bool readFileRecords(...); bool writeFileRecords(...);
bool readExceptionStatus(...); bool diagnostics(...);
bool readCommEventCounter(...); bool readCommEventLog(...);
bool reportServerId(...); bool readFifo(...);
bool readDeviceId(...); bool readDeviceIdAll(...);
bool sendOnly(const Frame&);

const ClientStats& stats() const;
Result lastError() const;
uint8_t lastException() const;
Exception lastExceptionCode() const;
void resetStats();
```

- Los helpers devuelven `false` por argumentos inválidos, transporte ocupado,
  tabla de pendientes llena o fallo inmediato de envío. Un fallo de envío se
  informa **una vez** por el retorno/`lastError()`; **no** se invoca el callback.
- Los argumentos inválidos fijan `lastError() = InvalidArgument` aunque no se
  encole nada. En línea serie eso incluye una petición a la unidad 248-255
  (reservadas, MODBUS over Serial Line V1.02, 2.2) y un broadcast (unidad 0)
  que no sea una escritura.
- Por TCP la respuesta se asocia por identificador de transacción y unidad.
  Si el pedido fue a la unidad 0xFF (servidor conectado directo a TCP/IP), la
  unidad de la respuesta no se mira: la Implementation Guide V1.0b, 4.4.1.3,
  dice que "no es significativa y debe descartarse". Cualquier otra unidad (a
  través de una pasarela) tiene que volver igual.
- Una respuesta de excepción tiene exactamente dos bytes (código de función con
  el bit 7 en 1 y código de excepción); cualquier otra cosa es `BadFrame` (APP
  V1.1b3, 7).
- Al completar una transacción el callback recibe `Ok`,
  `ExceptionReceived`, `BadFrame`, `Timeout` o `ConnectionLost`.
- `Result::ExceptionReceived` significa que el remoto respondió con excepción;
  `lastException()` es el código de cable (01, 02, 03, 04, 05, 06, 08, 0A, 0B).
- `setNextTimeout(ms)` es el override por petición; útil para un equipo lento
  detrás de una pasarela.
- En serie sólo hay una petición pendiente. `discardInput()` se llama antes de
  cada envío serie para que una respuesta tardía no satisfaga la siguiente.
- Las escrituras broadcast (unidad 0, FC05/06/0F/10/15/16) se envían sin respuesta
  y bloquean 100 ms de turnaround (Serial Line V1.02, 2.4.1), contados desde que
  `send()` vuelve, es decir, después de que el último carácter salió de la UART;
  con `MODBUS_RTU_BACKGROUND_TX=1` un broadcast sigue por el camino bloqueante por
  eso.  Un `Port` propio tiene que hacer lo mismo con la unidad 0.  Las lecturas
  broadcast se rechazan.

### Vida útil de los búferes y contrato del callback

`readHolding()` y los demás helpers asíncronos sólo encolan la petición. Los
punteros `values`, `bits`, `bytes`, `length`, `count` y `records` deben seguir
siendo válidos hasta que se ejecute el callback o venza el timeout. Un arreglo
local de una función que retorna antes de `task()` **no** es válido: usa un
miembro, un búfer estático o un ring de la aplicación.

En una escritura broadcast el callback (si se pasa) se ejecuta dentro de la
llamada, antes de retornar, porque no hay respuesta; es comportamiento
documentado. `ClientStats::requests/responses` cuentan peticiones lógicas, así
que la paginación FC2B puede enviar más tramas que `requests`.

## DeviceHooks

Sobrescribe sólo los servicios opcionales que necesites:

```cpp
virtual Result readFile(uint16_t file, uint16_t record, uint16_t words,
                        uint16_t* out);
virtual Result writeFile(uint16_t file, uint16_t record, uint16_t words,
                         const uint16_t* in);
virtual Result readFifo(uint16_t address, uint16_t* out, uint16_t& count);
virtual uint8_t exceptionStatus();
virtual Result diagnostics(uint16_t subfunction, uint16_t data, uint16_t& out);
virtual Result serverId(uint8_t* out, uint16_t capacity, uint16_t& length);
virtual uint8_t runIndicator();       // 0xFF = ON, 0x00 = OFF
virtual Result additionalData(uint8_t* out, uint16_t capacity, uint16_t& length);
virtual const char* deviceId(uint8_t objectId);
virtual uint8_t deviceIdConformity(); // 0x81/0x82/0x83; por defecto: según deviceId()
```

La forma heredada `serverId(uint8_t*, uint16_t&)` está obsoleta: la sobrecarga
con capacidad todavía la llama para que los hooks existentes compilen, pero no
recibe la capacidad y un hook que escriba más de 249 bytes desborda la trama.
Implementa la sobrecarga de tres argumentos. FC11 escribe Server ID, run
indicator y datos adicionales en el orden de APP. FC14/15 validan
archivo 1..0xFFFF y registro 0..0x270F antes de llamar al hook.

## Puertos

Todos implementan:

```cpp
bool begin();
void task();
Frame* receive();          // trama propiedad del puerto, válida hasta receive()
bool send(const Frame&);
bool connected();
bool isSerialLine(); bool isAsciiLine();
const PortStats& stats(); void resetStats();
void setAsciiDelimiter(uint8_t);
bool configureSerial(uint32_t baud, uint8_t config);
bool peerInfo(uint32_t peer, PeerInfo&);
void discardInput();
```

Mientras hay una trama pendiente, `task()` no lee sobre ella; el puntero es
estable hasta que `receive()` la entrega. Es el contrato MF-31 del búfer O1.

### RtuPort / AsciiPort

```cpp
RtuPort(Stream&, int16_t dePin = -1, bool deDirect = true, uint32_t baud = 9600);
RtuPort(HardwareSerial&, ...);   // sólo Arduino
AsciiPort(Stream&, ...);
AsciiPort(HardwareSerial&, ...); // sólo Arduino
void setBaudrate(uint32_t);
void setInterFrameTime(uint32_t microseconds);
void setInterCharacterTimeout(uint32_t milliseconds); // ASCII

// Los módulos tipo MAX485 sacan DE y RE por separado.  Con sólo DE no alcanza:
// con RE en alto el receptor queda apagado y el puerto no oye nada.  Esto mueve
// las dos líneas juntas: transmitir => DE activo y RE liberado, recibir => lo
// contrario.  reDirect sigue el mismo sentido que deDirect.
void setReceiverEnablePin(int16_t rePin, bool reDirect = false);

// Solo si la librería se compila con MODBUS_RTU_BACKGROUND_TX=1 (ver PROTOCOL.md):
bool transmitting() const;   // RtuPort: una trama todavía está saliendo del UART
```

RTU usa CRC-16, ADU de 4..256 bytes, framing t3.5 y guarda t1.5 intra-trama.
Los dos temporizadores son los de *MODBUS over Serial Line* V1.02, 2.5.1.1: 3,5 y
1,5 tiempos de carácter hasta 19200 Bps, y los valores fijos de 1,750 ms y 750 us
por encima. El mismo documento fija el formato serie: por defecto paridad par (8E1
en RTU, 7E1 en ASCII), y "el uso de sin paridad requiere 2 bits de parada" (8N2,
7N2). La librería no abre el UART, lo abre el sketch, así que esa elección es del
sketch: los ejemplos usan `SERIAL_8E1`. SoftwareSerial sólo puede hacer 8N1, un
bit de parada menos que el documento; funciona contra la mayoría de los
adaptadores, pero tenelo presente si un bus con nodos SoftwareSerial se porta mal.
`send()` espera el silencio t3.5 antes de activar DE/RE. ASCII usa `:` + hex +
LRC + CR + delimitador final (LF por defecto), 7 bits de datos y paridad par a
nivel de sketch. `configureSerial()` sólo funciona si el puerto se construyó con
un `HardwareSerial`; si no, configura la UART en el sketch.

**Tiempos.**  La escritura de una trama serie es síncrona dentro de `send()` (y
por tanto de `task()`): los bytes salen a la velocidad configurada y la llamada
retorna tras el último.  Una ADU máxima de 256 bytes tarda unos 290 ms a
9600 bps, y una respuesta de 10 bytes unos 9 ms.  Ninguna llamada espera una
respuesta; el timeout se comprueba después, en las siguientes llamadas a
`task()`.

### TcpServerPort / TcpClientPort

```cpp
TcpServerPort<SERVER, CLIENT, bool SECURE = false>(
    uint16_t port, uint32_t frameTimeoutMs = 1000, uint32_t idleTimeoutMs = 0,
    uint32_t evictIdleMs = 0);
TcpClientPort<CLIENT>(uint32_t frameTimeoutMs = 1000);
bool connect(IPAddress, uint16_t port);
void disconnect();
void onAccept(AcceptCallback, void* context = nullptr);
void setPeerRole(uint8_t slot, uint8_t role);
CLIENT* clientAt(uint8_t slot);
```

`disconnects()` cuenta las conexiones que el servidor tuvo que descartar, para que una
corrida de banco distinga un par callado de uno roto.

**Nagle está desactivado.**  Tanto `TcpServerPort` (al aceptar) como `TcpClientPort` (al
conectar) llaman a `setNoDelay(true)` cuando el tipo de cliente lo tiene, detectado en
tiempo de compilación para que cualquier otro cliente compile igual.  Sin eso una
petición o respuesta pequeña puede esperar decenas de milisegundos: medido en un
servidor ESP8266, una conexión, la mediana pasó de 50,1 ms a 5,4 ms, y en un cliente
ESP32-S3 de unos 312 ms a 46 ms.

MBAP longitud 2..254, protocol id 0; las tramas parciales se almacenan y los
timeouts de inactividad/trama parcial cierran la conexión. `task()` acepta como
mucho `kMaxTcpClients` conexiones nuevas por llamada. Si todos los slots están
ocupados y se conecta un cliente más, se cierra la conexión más vieja sin uso
para hacerle lugar, como recomienda la Guía de Implementación de Mensajería
(V1.0b, 4.2.1). "Sin uso" es que no está en medio de una petición y lleva
callada al menos `evictIdleMs`; el valor por defecto, 0, es cualquier conexión
que no esté en medio de una petición. `setEvictIdleMs(30000)` conserva el slot
de un cliente que habló en los últimos 30 s y rechaza al nuevo;
`setEvictIdleMs(kNeverEvict)` rechaza toda conexión de más. `evictions()`
cuenta los cierres y `stats().overrunErrors` los rechazos.

Tres puntos más siguen la misma guía. Un servidor al que se llega directo por TCP
contesta el Identificador de Unidad 0xFF y el 0 además de su propia unidad, y
devuelve el valor que recibió (4.4.1.2). Un mensaje cuyo Identificador de
Protocolo no es 0 se descarta por su largo y la conexión sigue abierta (4.4.2.2);
sólo un largo fuera de 2..254 la cierra, porque el flujo no se puede
resincronizar. Y las conexiones aceptadas y las salientes llevan keep-alive de TCP
donde el core lo ofrece (ESP8266, ESP32), con las cifras de la guía: dos horas de
inactividad, una sonda cada 75 s, ocho sondas (4.3.2);
`setKeepAlive(idleSeconds, intervalSeconds, probes)` las cambia y
`setKeepAlive(0)` lo apaga. TCP usa transaction ids y permite varias peticiones
pendientes. `peerInfo` devuelve IPv4/puerto/slot remotos; `onAccept` y
`setPeerRole` permiten que un servidor TLS vincule un rol a la conexión antes de
la primera petición.

### TlsPort

`TlsClient` en ESP32/ESP8266; `TlsServer` en ESP8266 BearSSL. Experimental:
extracción de rol, servidor ESP32 y pruebas OpenSSL pendientes. Ver
[`TLS.md`](TLS.md). Nunca uses `setInsecure()` en producción.

## Gateway

```cpp
Gateway(Port& downstream, Port& upstream, Clock clock,
        uint32_t timeoutMs = 1000);
bool begin();
bool addRoute(uint8_t downstreamUnit, uint8_t upstreamUnit);
void task();
```

Unidad desconocida: silencio en serie y 0A en TCP. Broadcast se reenvía pero no
se responde; requiere un `addRoute(0, unidadDestino)` explícito (la dirección
broadcast siempre sale como unidad 0) y los broadcasts que no caben en la cola
de 4 se descartan en silencio. Las excepciones del destino se reenvían sin modificar; timeout es
0B, fallo de envío 04, cola llena/ocupado 06. Las peticiones TCP→serie usan una
cola FIFO acotada.

## Aggregator

```cpp
Aggregator(Server& local, Clock clock);
bool addHolding(Client&, uint8_t unit, uint16_t from, uint16_t to,
                uint16_t count, uint32_t periodMs);
bool addInput(Client&, uint8_t unit, uint16_t from, uint16_t to,
              uint16_t count, uint32_t periodMs);
void task();
```

Sondea esclavos y publica una copia en el banco del servidor local, cada valor en la
misma tabla que tiene en el esclavo (APP V1.1b3, 4.3): `addHolding()` lee registros
holding (FC03) hacia registros holding, `addInput()` lee registros de entrada (FC04)
hacia registros de entrada. El bloque de destino tiene que existir en esa tabla; un
espejo de holding suele ser `BlockAccess::ReadOnly`, así una escritura remota recibe
02. Los documentos de MODBUS no definen un "agregador": es una aplicación de `Server`
y `Client`. Para que un maestro TCP lea y escriba los esclavos mismos, usá `Gateway`.

## Configuración (`Config.h`)

| Macro | AVR | 32 bits |
|---|---|---|
| `MODBUS_MAX_PENDING` | 2 | 8 |
| `MODBUS_MAX_TCP_CLIENTS` | 4 | 4 |
| `MODBUS_MAX_ROUTES` | 4 | 4 |
| `MODBUS_MAX_SLAVES` | 4 | 4 |
| `MODBUS_ENABLE_FILE_RECORDS` | 0 | 1 |
| `MODBUS_ENABLE_DEVICE_ID` | 0 | 1 |
| `MODBUS_ENABLE_DIAGNOSTICS` | 0 | 1 |
| `MODBUS_ENABLE_ON_WRITE` | 1 | 1 |
| `MODBUS_EASY_POLLS` | 4 | 4 |
| `MODBUS_EASY_BLOCKS` | 4 | 4 |
| `MODBUS_EASY_SLOW_AFTER` | 3 | 3 |
| `MODBUS_EASY_SLOW_MS` | 5000 | 5000 |

`MODBUS_SMALL_RAM` es el interruptor que decide los valores por defecto de AVR de la
tabla: lee `RAMEND - RAMSTART <= 2048`, así que sigue la RAM real de la pieza y no su
nombre.  Eso es lo que hace que un clon de 2 KB con otro nombre de chip se comporte como
una pieza de 2 KB.  Defínelo tú sólo para anular esa medición.

En ATmega328P/168, reactivar un grupo opcional emite `#warning` porque compite
con el sketch por 2 KB de RAM.  Definí la macro en el build -- `build_flags`
en PlatformIO, `--build-property` en arduino-cli, o un `build_opt.h` al lado del
sketch en el IDE de Arduino.  Un `#define` en el sketch no llega a la librería y
deja a las dos con definiciones distintas de la misma clase; ver
[AVR.md](AVR.md#configuración).  Lo mismo vale para los tamaños de la tabla
(`MODBUS_MAX_PENDING`, `MODBUS_EASY_POLLS`, `MODBUS_MAX_ROUTES`, `MODBUS_MAX_SLAVES`,
`MODBUS_GATEWAY_PENDING`): un `#define` de ellos en el sketch se rechaza al enlazar.
`MODBUS_ENABLE_ON_WRITE=0` elimina `Server::onWrite` y cuesta cero RAM/flash; es
el único interruptor opcional que no emite `#warning` en AVR.

## Errores

`Result` es el espacio de estado local; `Exception` es el código de cable. Ver
[`ERRORS.md`](ERRORS.md) para el mapeo y la política de escritura.
