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
| R-37/50/54 | sin NULL/MD5/SHA-1 | deshabilitar en la pila |
| R-57/58/60 | fragmento 512, renegociación | configurar en la pila |
| R-16…R-31 | rol opcional OID 1.3.6.1.4.1.50316.802.1 | la aplicación valida y llama `setPeerRole` |
| R-05 | MBAP sin cambios dentro de TLS | `TlsPort` sólo transporta bytes |
| R-65 | rol no autorizado -> excepción 01 | hooks de `Server` antes de `Pdu::process` |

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
