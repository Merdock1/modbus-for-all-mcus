# Errores y verificación de comunicación

La librería devuelve códigos, no imprime logs.

## `Result` (estado local)

`Ok`, `NoResponse`, `BadFrame`, `Timeout`, `Busy`, `CrcError`, `FrameError`,
`ConnectionLost`, `ProtocolError`, `InvalidArgument`, `ExceptionReceived`.

## `Exception` (código Modbus)

`IllegalFunction` (01), `IllegalAddress` (02), `IllegalValue` (03),
`ServerFailure` (04), `Acknowledge` (05), `ServerBusy` (06), `MemoryParity`
(08), `GatewayPathUnavailable` (0A), `GatewayTargetFailed` (0B).

El cliente reporta `ExceptionReceived` y expone `lastException()` /
`lastExceptionCode()`. Nunca convierte el byte de excepción en un error local.

## Estadísticas

- `PortStats`: tramas, bytes, CRC, framing, protocolo, timeouts.
- `ServerStats`: peticiones, respuestas, excepciones, ignoradas.
- `ClientStats`: peticiones, respuestas, timeouts, excepciones, BadFrame,
  errores de transporte.
- `Server::onError` recibe `RequestInfo` (unit, FC, address).
- `Server::onAuthorize` permite denegar con excepción 01 antes de procesar.

## Pasarela

- unidad desconocida: silencio en serie, 0A en TCP;
- broadcast: nunca responde;
- fallo de envío: 04;
- timeout: 0B;
- excepción del destino: se reenvía sin modificar;
- cola TCP→serie; llena: 06.

## Límites

No hay reintentos automáticos ni logs persistentes. Los contadores viven en RAM.  Hay fuzzing determinista de PDU y framing RTU
en ASan/UBSan.
TLS no está probado aún contra OpenSSL; no se debe declarar producción.
