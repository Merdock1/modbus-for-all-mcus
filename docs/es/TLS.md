# TLS / MODBUS-TCP Security

Estado: cliente ESP32/ESP8266 y servidor ESP8266 BearSSL **experimentales**.
Servidor ESP32, extracción de rol X.509 y prueba OpenSSL pendientes. No debe
anunciarse como MODBUS/TCP Security de producción.

## Requisitos de diseño

- puerto 802;
- TLS 1.2 o superior; sin SSL/TLS 1.0/1.1;
- autenticación mutua con certificados X.509v3;
- cifrados ECDHE-RSA/ECDSA-AES128-GCM-SHA256 y sin NULL/MD5/SHA-1;
- certificados y claves provistos por la aplicación, nunca en el repositorio;
- validación de vigencia con reloj real (NTP/RTC) antes del handshake;
- AVR/Nano no soportan TLS por límite físico de RAM.

## API

`TlsClient` existe en ESP32 (`WiFiClientSecure`) y ESP8266
(`BearSSL::WiFiClientSecure`). `TlsServer` existe en ESP8266 como
`TcpServerPort<BearSSL::WiFiServerSecure, BearSSL::WiFiClientSecure, true>`; el
sketch configura certificado, clave y CA de clientes con `server()`.

```cpp
template <class CLIENT>
class TlsClientPort : public Port {
    bool connect(const char* host, uint16_t port = 802);
    bool connect(IPAddress ip, uint16_t port = 802);
    CLIENT& client();       // CA, certificado y clave
    void setRole(uint8_t role); // rol definido por la aplicación
};
```

`Server` tiene tres hooks de autorización (el de rango completo tiene prioridad):

```cpp
bool onAuthorize(void* ctx, uint32_t peer, uint8_t function, uint16_t address);
bool onAuthorizePeer(void* ctx, const PeerInfo& peer,
                     uint8_t function, uint16_t address);
bool onAuthorizeRequest(void* ctx, const PeerInfo& peer,
                        const AuthRequest& request);
```

Si cualquiera devuelve `false`, el servidor responde excepción 01 antes de
procesar la PDU. `PeerInfo` contiene IPv4 en texto, puerto remoto, slot de
conexión, bandera TLS y rol. El cliente TLS puede llamar `setRole()` después de
validar el certificado. Un servidor TLS puede inspeccionar la conexión aceptada
en `onAccept()` y llamar `setPeerRole(slot, role)` antes de atender la primera
petición:

```cpp
tlsServer.onAccept(validateClient, &app);
// validateClient(ctx, slot, client) -> tlsServer.setPeerRole(slot, role)
```

El analizador de la extensión de rol X.509 sigue pendiente; el hook sólo
garantiza que la aplicación pueda vincular su decisión a la conexión.

## Requisitos SEC y decisión de diseño

| ID | Requisito | Decisión |
|---|---|---|
| R-01/32/34 | TLS ≥1.2, sin SSL/1.0/1.1 | fijar versión mínima |
| R-02/06/10/41/44 | autenticación mutua X.509v3 | el servidor exige certificado de cliente |
| R-14/39/61 | ECDHE-RSA/ECDSA-AES128-GCM-SHA256 | lista blanca inicial |
| R-37/50/51/53/54 | sin `TLS_NULL_WITH_NULL_NULL`; sin HMAC-MD5, HMAC-SHA-1 ni HMAC nulo; sin SHA-1 en la PRF | deshabilitar en la pila |
| R-48/49 | suite con cifrado donde se requiere cifrado; cifrado nulo solo donde no se requiere | solo se ofrecen las suites AES-GCM de arriba, así que el tráfico siempre va cifrado; sin suite de cifrado nulo (R-49, R-66/67 no se usan) |
| R-46/52/55/59 | cadena completa, HMAC-SHA-256 y PRF SHA-256, sin compresión | configuración de la pila |
| R-57/58/60 | fragmento 512, renegociación | configurar en la pila |
| R-16…R-30, R-65 | rol opcional OID 1.3.6.1.4.1.50316.802.1, un solo rol por certificado | la aplicación valida y llama `setPeerRole` |
| R-05 | MBAP sin cambios dentro de TLS | `TlsPort` sólo transporta bytes |
| R-31 | pedido rechazado por la autorización -> excepción 01 (función ilegal) | hooks de `Server` antes de `Pdu::process` |

La pila TLS y el almacenamiento de claves son responsabilidad del sketch; la
librería no llama `setInsecure()` ni guarda claves en el repositorio.

## Matriz de plataformas

| Plataforma | Stack | Cliente | Servidor mTLS | Notas |
|---|---|---|---|---|
| ESP32 | mbedTLS / WiFiClientSecure | sí | pendiente | objetivo principal |
| ESP8266 | BearSSL | sí | sí, RAM ajustada | probar |
| STM32 + Ethernet | mbedTLS/wolfSSL | depende | depende | documentar |
| RP2040/Pico W | mbedTLS/altcp | depende | depende | futuro |
| AVR Nano/Uno | ninguno | **no** | **no** | límite físico |

## Provisión de certificados

- el sketch entrega CA, certificado de cliente y clave privada; nunca se
  commitea una clave;
- almacenar en NVS/flash con control de acceso;
- validar la hora antes del handshake; fallar cerrado si el reloj no es válido;
- un perfil de desarrollo con CA local y `setInsecure()` sólo en un ejemplo
  separado, nunca por defecto.

### Armar una CA local y los dos certificados

Para un banco propio, generá la CA, el servidor y el cliente con `openssl`:

```bash
# 1) la CA
openssl req -x509 -newkey rsa:2048 -sha256 -days 3650 -nodes \
  -keyout ca.key -out ca.crt -subj "/CN=Mi CA de prueba Modbus" \
  -addext "basicConstraints=critical,CA:TRUE,pathlen:0" \
  -addext "keyUsage=critical,keyCertSign,cRLSign"

# 2) el servidor, con la direccion a la que se conecta la placa en un SAN de tipo DNS
A=192.0.2.10            # la direccion de tu servidor
openssl req -new -newkey rsa:2048 -sha256 -nodes \
  -keyout server.key -out server.csr -subj "/CN=$A"
printf 'basicConstraints=critical,CA:FALSE\nkeyUsage=critical,digitalSignature,keyEncipherment\nextendedKeyUsage=serverAuth\nsubjectAltName=DNS:%s,DNS:modbus-server.local,DNS:localhost\n' "$A" > server.ext
openssl x509 -req -in server.csr -CA ca.crt -CAkey ca.key -CAcreateserial \
  -days 825 -sha256 -extfile server.ext -out server.crt

# 3) el cliente
openssl req -new -newkey rsa:2048 -sha256 -nodes \
  -keyout client.key -out client.csr -subj "/CN=modbus-client.local"
printf 'basicConstraints=critical,CA:FALSE\nkeyUsage=critical,digitalSignature\nextendedKeyUsage=clientAuth,serverAuth\nsubjectAltName=DNS:modbus-client.local\n' > client.ext
openssl x509 -req -in client.csr -CA ca.crt -CAkey ca.key -CAcreateserial \
  -days 825 -sha256 -extfile client.ext -out client.crt

# 4) revisar la cadena antes de grabar nada
openssl verify -CAfile ca.crt server.crt client.crt
```

El texto PEM va al sketch como lo aprovisione tu aplicación.  La referencia de código son
`TlsClient` y `TlsServer` en `examples/`; los dos leen los certificados de macros
`<Nombre>_CERT` que llena el sketch.  `ca.key`, `server.key` y `client.key` no entran al
repositorio: una clave privada en Git es una clave que ya no controlás.

### Trampas medidas en el banco (2026-12-05)

Todas dan el mismo `-9984` opaco del wrapper de Arduino, así que conviene
conocerlas antes de sospechar de la librería:

| Síntoma | Causa | Solución |
|---|---|---|
| El handshake falla en ~100 ms y el mismo certificado funciona desde un PC | El certificado del servidor lleva `subjectAltName = IP:<dir>`.  mbedTLS en Arduino-ESP32 compara el nombre como texto y no acepta SAN de tipo IP; OpenSSL sí, y por eso el PC lo valida | Poner la dirección como SAN de tipo **DNS**: `subjectAltName=DNS:<dirección-del-servidor>,DNS:modbus-server.local`.  Así mbedTLS lo compara con el texto que recibió |
| Lo mismo después de corregir el SAN | La placa no tiene una hora plausible y falla la ventana de validez | `settimeofday()` con una época grabada al compilar antes de conectar, y NTP sólo como refinamiento |
| El cliente parece colgarse en `connect()` | El servidor se bloqueaba en `accept()` con un handshake atascado | Dar un hilo y un tiempo límite a cada conexión |

Sacarle el motivo al wrapper cuesta un paso extra, porque devuelve un error
genérico: tras el handshake, `mbedtls_ssl_get_verify_result()` entrega los flags,
y `0x4` es `BADCERT_CN_MISMATCH`.  El 2026-12-05 el banco midió la autenticación mutua funcionando en los dos
sentidos contra un ESP32-WROOM, una vez puesto el reloj antes del handshake y con
la dirección en un SAN de tipo DNS, como dice la tabla.

## Plan de pruebas pendiente

1. `s_server`/`s_client` de OpenSSL con CA local, mTLS, TLS 1.2 y rechazo de
   1.0/1.1.
2. Certificado de cliente incorrecto -> fallo de handshake, sin PDU procesada.
3. Certificado ausente -> fallo de handshake.
4. Rol A lee, rol B escribe, rol C denegado -> excepción 01.
5. Fragmento máximo de 512 bytes y renegociación.
6. Pasarela RTU↔TLS y TLS↔TCP.
7. Presupuesto de memoria/flash por placa antes de habilitarlo por defecto.

La matriz completa de requisitos SEC y el plan detallado están en
[`../TLS.md`](../TLS.md).

## Decisiones abiertas

- D-3 (autorización por rol): ¿aprobada? por defecto, denegar.
- D-4 (suite de sólo autenticación NULL-SHA256): incluirla desactivada.
- Qué placas de nivel X se prueban oficialmente en CI (D-6).
- Formato de almacenamiento de certificados por plataforma.

El cliente es experimental tras compilar en ESP32 y ESP8266.  El servidor es
experimental tras compilar en ESP8266; la prueba con un par OpenSSL y la política
de autorización por rol siguen pendientes antes de llamarlo listo para producción.

Estado medido el 2026-12-05: el **cliente** de ESP32 contra un servidor en el PC
funciona con autenticación mutua (`TLS connect=1 handshake=1311 ms`, y el servidor
registra el CN del cliente).  El **servidor** TLS no existe en Arduino-ESP32: el
núcleo no expone socket seguro de servidor, así que el servidor sólo está
disponible en ESP8266.  Las trampas medidas están en la sección de provisión de
certificados de arriba.
