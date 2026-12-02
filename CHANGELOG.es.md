# Registro de cambios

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
