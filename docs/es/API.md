# Referencia de API — 5.0.0-beta.2

Todos los tipos públicos están en `namespace modbus`. Incluye
`modbus/Modbus.h` para núcleo y servicios, y el encabezado del transporte que
uses (`modbus/RtuPort.h`, `modbus/AsciiPort.h`, `modbus/TcpPort.h`,
`modbus/TlsPort.h`). `ModbusForAllMCUs.h` incluye núcleo y servicios.

## RegisterBank

```cpp
enum class BlockAccess : uint8_t { ReadWrite, ReadOnly };

class RegisterBank {
  struct Block { Area area; uint16_t start; uint16_t* values;
                 uint16_t count; BlockAccess access; };

  RegisterBank(Block* blocks = nullptr, uint8_t capacity = 0);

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
- `checkWrite` devuelve `IllegalAddress` si la dirección no está mapeada,
  `IllegalValue` si el bloque es de sólo lectura o el banco está bloqueado, o el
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
void setUnit(uint8_t);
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

Un bloque de sólo lectura o `bank.setReadOnly(true)` responde excepción 03; un
`WriteValidator` puede responder 03/04/06. Las escrituras múltiples se validan
antes de cambiar cualquier valor.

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
  encole nada.
- Al completar una transacción el callback recibe `Ok`,
  `ExceptionReceived`, `BadFrame`, `Timeout` o `ConnectionLost`.
- `Result::ExceptionReceived` significa que el remoto respondió con excepción;
  `lastException()` es el código de cable (01, 02, 03, 04, 05, 06, 08, 0A, 0B).
- `setNextTimeout(ms)` es el override por petición; útil para un equipo lento
  detrás de una pasarela.
- En serie sólo hay una petición pendiente. `discardInput()` se llama antes de
  cada envío serie para que una respuesta tardía no satisfaga la siguiente.
- Las escrituras broadcast (unidad 0, FC05/06/0F/10/16) se envían sin respuesta
  y bloquean 100 ms de turnaround; las lecturas broadcast se rechazan.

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
virtual uint8_t deviceIdConformity(); // 0x81/0x82/0x83
```

La forma heredada `serverId(uint8_t*, uint16_t&)` sigue siendo llamada por la
sobrecarga con capacidad, así que los hooks existentes compilan. FC11 escribe
Server ID, run indicator y datos adicionales en el orden de APP. FC14/15 validan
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
```

RTU usa CRC-16, ADU de 4..256 bytes, framing t3.5 y guarda t1.5 intra-trama.
`send()` espera el silencio t3.5 antes de activar DE/RE. ASCII usa `:` + hex +
LRC + CR + delimitador final (LF por defecto), 7 bits de datos y paridad par a
nivel de sketch. `configureSerial()` sólo funciona si el puerto se construyó con
un `HardwareSerial`; si no, configura la UART en el sketch.

### TcpServerPort / TcpClientPort

```cpp
TcpServerPort<SERVER, CLIENT, bool SECURE = false>(
    uint16_t port, uint32_t frameTimeoutMs = 1000, uint32_t idleTimeoutMs = 0);
TcpClientPort<CLIENT>(uint32_t frameTimeoutMs = 1000);
bool connect(IPAddress, uint16_t port);
void disconnect();
void onAccept(AcceptCallback, void* context = nullptr);
void setPeerRole(uint8_t slot, uint8_t role);
CLIENT* clientAt(uint8_t slot);
```

MBAP longitud 2..254, protocol id 0; las tramas parciales se almacenan, los
timeouts de inactividad/trama parcial cierran la conexión y se reutiliza el slot
inactivo más antiguo. TCP usa transaction ids y permite varias peticiones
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
void task();
```

Sondea holding registers y los publica en el banco del servidor local. Hoy sólo
agrega holding registers.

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

En ATmega328P/168, reactivar un grupo opcional emite `#warning` porque compite
con el sketch por 2 KB de RAM. Define la macro antes de incluir la librería o en
`build_flags`.
`MODBUS_ENABLE_ON_WRITE=0` elimina `Server::onWrite` y cuesta cero RAM/flash; es
el único interruptor opcional que no emite `#warning` en AVR.

## Errores

`Result` es el espacio de estado local; `Exception` es el código de cable. Ver
[`ERRORS.md`](ERRORS.md) para el mapeo y la política de escritura.
