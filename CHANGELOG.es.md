# Registro de cambios

## [5.0.0-beta.2] — auditoría 2026-12-02

### Añadido

- **T1/G2**: `Server::onAuthorizePeer` recibe `PeerInfo` (IPv4, puerto remoto,
  slot, TLS y rol de aplicación). Los puertos TCP/TLS implementan
  `Port::peerInfo`; `TlsClientPort::setRole` guarda un rol definido por la
  aplicación tras validar el certificado.
- **T2/G1**: `BlockAccess::ReadOnly`, `RegisterBank::setReadOnly()` y
  `WriteValidator`. FC05/06/0F/10/16/17 responden 03/04/06 antes de cambiar el
  banco; las escrituras múltiples se validan de forma atómica.
- **M8**: `serverId(data, capacity, length)` con capacidad; `runIndicator()` y
  `additionalData()` separan los campos de FC11.
- **T5**: `deviceIdConformity()` es propiedad del equipo (mismo byte en todas
  las respuestas); los objetos demasiado grandes se omiten sin crear una página
  inalcanzable.
- **N6**: `Client::setNextTimeout(ms)` por petición y `setTimeout(ms)` global.
- **O1/O2/O3**: RTU recibe en su `Frame`; el `Server` no guarda otra trama; el
  `Client` sólo guarda la petición.

### Cambiado

- **API**: `Port::receive()` devuelve `Frame*` (trama propiedad del puerto) en
  vez de copiar. Los servicios la procesan in situ. Los puertos propios deben
  actualizar la firma.
- **T4**: un `begin()` rechazado (unidad 0/fuera de rango o fallo del puerto)
  bloquea `task()` hasta un begin correcto.
- **M4**: ejemplos RTU en 8E1; `begin(baud, config)` configura un
  `HardwareSerial` cuando está disponible.
- **T6**: los ejemplos TLS sincronizan el reloj antes del handshake; el ejemplo
  del README llama a `server.begin()` (T7).

### Corregido

- **N1**: se descarta la entrada serie antes de una nueva petición.
- **N3**: FC14/15 validan archivo 1..0xFFFF y registro 0..0x270F (excepción 02).
- **N5**: un fallo de envío se informa una vez y no invoca el callback.
- **N7**: FC11 escribe Server ID, run indicator y datos adicionales en orden;
  desaparece el búfer de 249 B en pila.
- **M2/M3**: guarda t1.5 intra-trama y silencio t3.5 antes de DE/RE.
- **M8/FC07**: sin hooks, el servidor responde 01 en vez de 0.

### Medido

- Nano: servidor RTU **664 B** (antes 1155), cliente RTU **979 B** (antes 1470),
  servidor ASCII **663 B**, cliente ASCII **990 B**; pila de `Pdu::process`
  **90 B** (antes 273). Tests host: **79**.

## [5.0.0-beta.1]

### Añadido

- D-2: `RegisterBank` usa bloques contiguos sobre arreglos del usuario;
  `StaticBank<N,B>` queda como comodidad para tests/sketches.
- D-7: comentarios del código y ejemplos en inglés; documentación en español.

### Corregido

- R1/R2: límite ASCII y decodificación en streaming; ASCII entra en Nano.
- R3: FC08/03 cambia el delimitador final.
- R4/R5/R6: modo escucha, contador/log de eventos y contadores 0B–12.
- R7/R8: broadcast sin respuesta y turnaround/pendiente.
- R9/M1/M5/R11: excepciones de hooks, FC inválidas, unidad serie, Busy.
- S1: dos tramas ASCII en un `task()` conservan la primera.
- S2/S3/S4/S6: FC0B/0C no se autocuentan; conformidad FC2B 81/82/83;
  unidad 0 serie rechazada; reinicio limpia eventos.

### Límites

TLS experimental; sin handshake OpenSSL, rol X.509 ni servidor ESP32.
Sin pruebas de hardware. Ver `CHANGELOG.md` para el detalle completo.
