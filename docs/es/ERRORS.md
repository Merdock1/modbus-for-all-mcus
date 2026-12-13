# Errores y verificación de comunicación

La librería devuelve códigos estructurados, no imprime logs. Así el núcleo es
auditable y la aplicación decide si registra, reintenta, alarma o publica un
indicador de calidad.

## Códigos `Result`

| Result | Significado |
|---|---|
| `Ok` | respuesta u operación completada |
| `IllegalFunction` | FC no soportada (excepción 01; estado local 0x20) |
| `IllegalAddress` | registro/archivo/FIFO/objeto inexistente, o escritura en bloque de sólo lectura o banco bloqueado (excepción 02; 0x21) |
| `IllegalValue` | cantidad, byte count o PDU inválidos (excepción 03; 0x22) |
| `ServerFailure` | fallo interno (excepción 04; 0x23) |
| `Acknowledge` | operación aceptada, aún en curso (excepción 05) |
| `ServerBusy` | servidor ocupado, reintentar más tarde; un validador puede devolverlo mientras el equipo está ocupado (excepción 06; 0x25) |
| `MemoryParity` | error de paridad de memoria (excepción 08) |
| `GatewayPathUnavailable` | ruta de pasarela no disponible (excepción 0A) |
| `GatewayTargetFailed` | el destino de la pasarela no respondió (excepción 0B) |
| `BadFrame` | la respuesta no coincide con la petición |
| `Timeout` | sin respuesta dentro del timeout |
| `Busy` | puerto o tabla de transacciones ocupados |
| `CrcError` | CRC RTU incorrecto (en `PortStats`) |
| `FrameError` | error de framing (en `PortStats`) |
| `ConnectionLost` | el par TCP se desconectó o falló el envío |
| `ProtocolError` | protocol id o longitud MBAP inválidos |
| `InvalidArgument` | cantidad, unidad u operación broadcast no permitida |
| `ExceptionReceived` | llegó una excepción Modbus; ver `lastException()` |

`toString(Result)` devuelve una descripción corta en inglés.

## Política de escritura

`RegisterBank::checkWrite()` decide antes de cambiar cualquier valor:

- dirección inexistente -> `IllegalAddress` (cable 02);
- bloque `BlockAccess::ReadOnly`, o `bank.setReadOnly(true)` ->
  `IllegalAddress` (cable 02; APP V1.1b3, sección 7: dirección no permitida
  para escribir);
- `WriteValidator` opcional -> su propio resultado, por ejemplo `ServerBusy`
  (cable 06, ocupado: reintentar más tarde) o `ServerFailure` (cable 04, fallo
  real). MODBUS no tiene excepción para un valor rechazado por una regla de la
  aplicación; ver `docs/es/API.md` para el patrón del registro de estado.

FC05/06/0F/10/16/17 validan la petición completa antes de escribir, de modo que
un rechazo nunca deja el mapa a medio actualizar. `bank.write()` directo también
respeta bloques de sólo lectura y el bloqueo global.

## Estadísticas

- `PortStats`: tramas, bytes, CRC, framing, protocolo, timeouts, overrun.
- `ServerStats`: peticiones, respuestas, excepciones, ignoradas.
- `ClientStats`: peticiones, respuestas, timeouts, excepciones, BadFrame,
  errores de transporte.
- `Server::onError` recibe `RequestInfo` (unidad, FC, dirección).
- `Server::onAuthorize` permite denegar con excepción 01 antes de procesar.
- `Server::onAuthorizePeer` recibe `PeerInfo` (IPv4, puerto, slot, TLS y rol).
- TCP/TLS: una escritura corta cierra la conexión y suma `protocolErrors`; el
  stream no se reutiliza tras un MBAP/PDU parcial.
- `Server` no responde hasta un `begin()` correcto; un begin rechazado lo deja
  bloqueado. Los helpers del cliente fijan `lastError()=InvalidArgument` ante
  argumentos inválidos, incluso si retornan antes de enviar.

## Qué se verifica en cada transporte

RTU (`RtuPort`) y ASCII (`AsciiPort`):

- RTU: CRC-16/MODBUS (byte bajo primero), 4..256 bytes; ASCII: LRC, 513
  caracteres máximo;
- el filtrado de unidad lo hacen `Server`/`Gateway`, no el puerto;
- CRC y framing incorrectos se cuentan y la trama se descarta;
- el silencio t3.5 delimita tramas; un hueco >1.5 caracteres dentro de una
  trama se cuenta como error de framing;
- `send()` espera el silencio t3.5 antes de activar DE/RE;
- `discardInput()` descarta una respuesta tardía antes de una nueva petición
  serie;
- broadcast (dirección 0) se marca y el `Server` lo procesa sin responder;
- una escritura broadcast serie se envía una vez, con 100 ms de turnaround; las
  lecturas broadcast se rechazan.

TCP (`TcpServerPort`/`TcpClientPort`):

- transaction id MBAP, protocol id 0, longitud 2..254, unit id;
- cabecera/PDU parcial se almacena sin bloquear; una cabecera o un PDU que no se completa
  en `frameTimeoutMs` (1 s) cierra esa conexión y cuenta un timeout;
- timeout de trama parcial cierra la conexión y suma `timeouts`;
- protocol id/longitud inválidos cierran y suman `protocolErrors`;
- desconexión del par -> `connected()` falso y peticiones pendientes con
  `ConnectionLost`;
- timeout de inactividad opcional y reemplazo del slot más antiguo.

## Pasarela

- unidad desconocida: silencio en serie, 0A en TCP;
- broadcast: nunca responde;
- fallo de envío: 04;
- timeout: 0B;
- excepción del destino: se reenvía sin modificar (incluye 05/06/08/0A/0B);
- cola TCP→serie; llena: 06;
- transaction id y unidad se restauran desde el contexto de bajada.

## Límites intencionales

- No hay reintentos automáticos: los decide la aplicación; un reintento no debe
  duplicar escrituras.
- No hay logs ni contadores persistentes; viven en RAM.
- No hay estimación de calidad de enlace: se exponen los contadores crudos.
- TLS es experimental; el handshake contra OpenSSL está pendiente y sus fallos
  todavía no se mapean a un `Result` estable.
