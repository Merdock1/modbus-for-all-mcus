# Arquitectura

```
core/        Frame, RegisterBank, Pdu, Result/Exception, Address, ServerState
transport/   Port + RtuPort, AsciiPort, TcpPort, TlsPort (experimental)
services/    Server, Client, Gateway, Aggregator
```

## Principios

- `core/` no depende de Arduino ni de red y se prueba en el host.
- `Port` es la única costura: `begin`, `task`, `receive()` (devuelve un puntero
  a la trama que posee el puerto; `task()` no debe leer sobre ella hasta que se
  entregue), `send`, más `connected`, `isSerialLine`,
  `isAsciiLine`, `stats`, `setAsciiDelimiter`, `peerInfo` y `discardInput`.
- Un `Port` mueve tramas completas; nunca interpreta un *function code*.
- `Server` aplica una PDU a un `RegisterBank` y a `DeviceHooks` opcionales.
- `Client` correlaciona respuestas, controla *timeouts* y valida ecos.
- `Gateway` reenvía PDUs entre dos puertos y mantiene una cola TCP→serie.
- `Aggregator` sondea esclavos y publica sus *holding registers* en un servidor
  local.
- Sin CRTP, sin herencia múltiple y sin memoria dinámica en el camino de datos.

## Servidor

```cpp
uint16_t holding[32] = {0};
modbus::RegisterBank::Block blocks[1];
modbus::RegisterBank bank(blocks);
modbus::RtuPort port(Serial, /*dePin=*/-1);
modbus::Server server(port, bank, /*unit=*/1);

void setup() {
    bank.addBlock(modbus::Area::Holding, 0, holding, 32);
    server.begin();
}
void loop() { server.task(); }
```

`Server` procesa **in situ** la trama que posee el puerto: no guarda una segunda
copia de 264 B. Mantiene un `ServerState` (modo escucha, contadores, registro de
eventos, delimitador ASCII) y estadísticas. Políticas opcionales:

```cpp
server.onAuthorize(policy, ctx);        // denegar -> excepción 01
server.onAuthorizePeer(policyPeer, ctx); // IP, puerto, slot, TLS y rol
server.onAuthorizeRequest(policyRange, ctx); // rango completo lectura/escritura
server.onError(errorCallback, ctx);      // RequestInfo (unidad, FC, dirección)
```

`PeerInfo` lo rellena el transporte cuando puede identificar el origen: IPv4 en
texto, puerto remoto, índice de conexión y bandera TLS. Los puertos serie lo
dejan a cero. El rol TLS lo define la aplicación: el sketch lo asigna después de
validar el certificado y el hook de autorización lo compara.

## Política de escritura

Todos los bloques mapeados son de lectura/escritura por defecto. Un bloque puede
marcarse de sólo lectura, o bloquearse todo el banco para mantenimiento; en ese
caso el servidor responde excepción 03 sin cambiar ningún valor. Un validador
puede rechazar valores concretos con 03/04/06 antes de aplicar la escritura. Las
escrituras de varios registros se validan completas primero, de modo que una
petición rechazada es atómica:

```cpp
bank.addBlock(modbus::Area::Holding, 100, constants, 4,
              modbus::BlockAccess::ReadOnly);
bank.setWriteValidator(validate, &app); // Ok / ServerBusy (ocupado) / ServerFailure
bank.setReadOnly(true);                 // modo mantenimiento
bank.update(holding(100), value);       // refresco del propietario en mapa ReadOnly
```

## Cliente

```cpp
modbus::RtuPort port(Serial1, -1);
modbus::Client client(port, millis, 1000);
uint16_t value;
void loop() {
    client.readHolding(1, 0, 1, &value);
    client.task();
}
```

El cliente guarda **una** trama de petición; las respuestas se procesan en la
trama del transporte y se entregan al callback mientras dura la llamada. Los
métodos de alto nivel cubren FC01–FC06, FC0F/10, FC14/15 (multi-registro),
FC16/17, FC07/08, FC0B/0C, FC11, FC18 y FC2B/0E (con paginación automática).
`requestRaw` cubre PDUs personalizadas. `lastError()` es el estado local;
`lastExceptionCode()` es la excepción de cable. `setNextTimeout(ms)` cambia el
timeout de la siguiente petición y `setTimeout(ms)` el valor por defecto.

## Pasarela y agregador

```cpp
modbus::RtuPort rtu(Serial1, -1);
modbus::TcpClient tcp;
modbus::Gateway gateway(rtu, tcp, millis);
gateway.addRoute(/*downstream*/ 1, /*upstream*/ 7);
```

```cpp
modbus::TcpServer localPort(502);
uint16_t map[32] = {0};
modbus::RegisterBank::Block blocks[1];
modbus::RegisterBank bank(blocks);
modbus::Server local(localPort, bank, 0);
modbus::Aggregator agg(local, millis);
bank.addBlock(modbus::Area::Holding, 10, map, 2,
              modbus::BlockAccess::ReadOnly);  // espejo: solo lo escribe agg
agg.addHolding(client, 1, /*desde*/ 0, /*hasta*/ 10, /*cantidad*/ 2, 1000);
```

## Errores

`Result` es el espacio de estado local (`0x20–0x28` para errores generados por
el servidor); `Exception` contiene los códigos de cable Modbus (01, 02, 03, 04,
05, 06, 08, 0A, 0B). La PDU traduce estado local a excepción de cable.
`Result::ExceptionReceived` significa que el remoto respondió con excepción; hay
que consultar `Client::lastExceptionCode()`.

## Presupuesto por plataforma

- ATmega328P: 32 registros, 2 pendientes, FC14/15/08/2B desactivadas. Ver
  [`AVR.md`](AVR.md).
- RTU y ASCII entran en 2 KB de RAM; TCP/TLS no son objetivos AVR.
- `scripts/avr_budget.sh` verifica RAM estática y pila en CI.
- TLS es experimental: cliente en ESP32/ESP8266, servidor en ESP8266 BearSSL.
  Servidor ESP32, extracción de rol y pruebas OpenSSL pendientes.

## Organización del repositorio

```
src/modbus/           librería
examples/             un sketch por rol o combinación
test/test_core/       pruebas de servicios y PDU en host
test/test_rtu|ascii|tcp|tls/  pruebas de transporte en host
test/test_interop/    servidor POSIX + cliente Python independiente
docs/modbus/          PDF oficiales de Modbus + EULA
```
