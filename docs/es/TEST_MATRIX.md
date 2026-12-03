# Matriz de pruebas

El orden sigue las combinaciones que importan en una instalación real:
transporte local, luego pasarelas y por último TLS.

| # | Combinación | Qué se prueba | Estado |
|---|---|---|---|
| 1 | **RTU → RTU** | bytes de `RtuPort`, CRC, t3.5, `Client` + `Server` | hecho |
| 2 | **TCP → TCP** | `TcpServerPort` + `TcpClientPort`, MBAP, cabecera partida | hecho |
| 3 | **RTU → TCP** | la pasarela mapea unidad RTU a TCP, reenvía PDU y devuelve la respuesta | hecho a nivel de trama |
| 4 | **TCP → RTU** | pasarela inversa, respuesta con el transaction id TCP original | hecho a nivel de trama |
| 5 | **Bytes RTU** | CRC bueno/malo, t3.5, límite 256/257, ráfaga y broadcast | parcial |
| 6a | **ASCII** | cliente/servidor, LRC, LRC malo, cambio de delimitador, CR inválido | hecho |
| 6 | **Bytes TCP** | MBAP, cabecera partida, timeout de PDU parcial, desconexión | parcial |
| 7 | **TLS → TLS** | MBAP/transaction sobre TLS; handshake real pendiente | parcial |
| 8 | **RTU → TLS** | pasarela RTU a cliente TLS | puerto existe; falta prueba |
| 9 | **TLS → RTU** | pasarela TLS a cliente RTU | sólo ESP8266; falta prueba |
| 10 | **TCP → TLS** | pasarela TCP a cliente TLS | puerto existe; falta prueba |
| 11 | **TLS → TCP** | pasarela TLS a cliente TCP | sólo ESP8266; falta prueba |
| 12 | **Concurrente mixto** | dos pasarelas y un agregador compartiendo banco | pendiente |
| 13 | **TCP externo** | servidor POSIX + cliente Python independiente (pymodbus 3.16) | hecho |

CONF §9 (Unit ID 255, primera/última dirección, bloque máximo, overflow),
límites FC03/FC10/FC17 y un fuzz determinista de 5000 PDUs están en
`test/test_core`. El framing RTU tiene un fuzz de 5000 flujos aleatorios en
`test/test_rtu`.

## Pruebas de seguridad de aplicación

En `test/test_core`:

- bloques de sólo lectura, bloqueo global y escritura atómica multiregistro;
- validador de escritura que responde 03/06;
- autorización con `PeerInfo`, FC17 con rango de escritura fuera de política y
  `onAuthorizeRequest` con rango completo;
- `Server::begin()` obligatorio; begin rechazado deja el servidor bloqueado;
- FC11 con capacidad y orden de campos; FC2B con conformidad estable y objeto
  demasiado grande;
- FC14/15 validan archivo/registro y FC15 valida todos los subpedidos antes de
  escribir;
- fallo de envío sin callback; timeout por petición; argumento inválido fija
  `lastError()`;
- banco con cruce de 0xFFFF y `count()` de 32 bits.

## Transporte

En `test/test_rtu`, `test/test_ascii`, `test/test_tcp` y `test/test_tls`:

- RTU: trama pendiente que no se sobrescribe, CRC, 256/257, ruido;
- ASCII: dos tramas en un `task()`, delimitador, CR fuera de posición;
- TCP: escritura parcial cierra la conexión, `peer=0` rechazado, reparto
  rotatorio entre clientes, peer info/rol, idle timeout;
- TLS: MBAP, puerto real en `peerInfo`.

## Añadir pruebas

Las pruebas de bytes pertenecen a `test/test_transport` con un par
stream/socket falso. Cada corrección de auditoría debe traer una prueba que
falle con el código anterior y pase con el corregido.
