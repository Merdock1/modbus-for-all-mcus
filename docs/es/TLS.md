# TLS / MODBUS-TCP Security

Estado: cliente ESP32/ESP8266 y servidor ESP8266 BearSSL experimentales.
Servidor ESP32, extracción de rol X.509 y prueba OpenSSL pendientes.

- puerto 802;
- TLS 1.2 o superior;
- autenticación mutua con certificados X.509v3;
- certificados y claves provistos por la aplicación, nunca en el repositorio;
- `Server::onAuthorize` permite aplicar políticas por peer/FC/dirección;
- AVR/Nano no soportan TLS por límite físico de RAM.

La matriz de requisitos SEC y el plan de pruebas están en
[`../TLS.md`](../TLS.md).
