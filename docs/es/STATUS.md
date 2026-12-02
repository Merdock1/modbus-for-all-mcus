# Estado — 5.0.0-beta.2, candidato del núcleo

Alcance completado: **RTU, ASCII y TCP** servidor/cliente, gateway y agregador,
desde ATmega328P (Nano/Uno) hasta ESP32. TLS es experimental y no forma parte
del núcleo listo para producción.

## Evidencia

| Comprobación | Resultado |
|---|---|
| Tests host | **79** (64 core/servicios + 15 transporte), ASan/UBSan |
| Ejemplos | **19/19** del script (Nano, Uno, Blue Pill, ESP32, ESP8266) |
| AVR | RTU servidor 664 B; cliente 979 B; ASCII servidor 663 B; cliente 990 B |
| Interoperabilidad | servidor POSIX + cliente Python independiente; pymodbus 3.16 |
| CI | host + presupuesto AVR + transporte + compilación estricta + ejemplos |

## Auditoría integral 2026-12-02 (5.0.0-beta.2)

- **T1**: `Server::onAuthorizePeer` recibe `PeerInfo` (IPv4, puerto remoto, slot
  de conexión, TLS y rol de aplicación); TCP/TLS lo rellenan. La extracción del
  rol X.509 en el servidor sigue pendiente.
- **T2/G1**: bloques de sólo lectura, `setReadOnly()` global y
  `WriteValidator` por valor; FC05/06/0F/10/16/17 rechazan con 03/04/06 antes de
  cambiar el banco (atómico).
- **T4**: un `begin()` rechazado bloquea `task()` hasta un begin correcto.
- **T5**: FC2B informa un único byte de conformidad; los objetos que no caben en
  una PDU se omiten en vez de crear una página siguiente inalcanzable.
- **T6**: los ejemplos TLS sincronizan el reloj antes del handshake.
- **T7**: el ejemplo de servidor del README llama a `server.begin()`.
- **M2/M3**: guarda t1.5 intra-trama, silencio t3.5 antes de DE/RE y descarte de
  respuestas tardías en serie.
- **M8/N3/N5/N6/N7**: FC11 con capacidad y orden correcto, validación de
  archivo/registro en FC14/15, sin callback en fallo de envío,
  `setNextTimeout()` y `serverId()` con capacidad.
- **O1/O2/O3**: RTU recibe en la trama, el Server no guarda otra trama y el
  Client sólo guarda la petición. Medido en Nano: 664 B servidor RTU (antes
  1155), 979 B cliente RTU (antes 1470).

## Límites conocidos / no listo para producción

1. **Handshake TLS** contra OpenSSL no se ejecuta en CI; el servidor TLS ESP32
   no existe. `TlsPort` es experimental.
2. La extracción del rol X.509 y su enlace con `PeerInfo::role` está pendiente;
   `onAuthorizePeer` permite una política de aplicación.
3. No hay pruebas de hardware (RS-485, Ethernet, WiFi) automatizadas.
4. No hay puertos nativos ESP-IDF ni hooks de bloqueo para RTOS; ver
   `docs/PLATFORMS.md`.
5. Los ejemplos ASCII configuran 7E1; verificar que el equipo remoto use el mismo
   formato.

No declarar TLS de producción hasta que pase el plan de `docs/TLS.md` en la
placa objetivo.
