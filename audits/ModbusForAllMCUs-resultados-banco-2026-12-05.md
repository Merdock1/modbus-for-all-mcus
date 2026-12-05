# Modbus for All MCUs — Resultados del banco de hardware (corrida 20261205-093558)

Fecha: 2026-12-05 · Autor: auditor (Claude) · Destinatario: propietario y editor
Evidencia: `audits/hw/results/20261205-093558/` (commit `0debc7d`, 5 archivos sin confirmar).
Ejecutó el propietario con `bash audits/hw/run_bench.sh`; el auditor leyó los registros.

## 1. Resumen

| Paso | Camino | Resultado que dio el script | Lectura del auditor |
|---|---|---|---|
| 10 | PC → TCP → ESP32-S3 → RS-485 → STM32F411 | 34/36 | 1 pedido perdido en 1000 (real) y 1 corte de conexión (real, intermitente) |
| 40 | mismo camino, segunda pasada | 35/36 | 1 pedido perdido en 1000 (real, se repite) |
| 11 | batería del editor, pasarela | 6/6 | correcto |
| 12 | batería del editor, F411 | 11/12 | fallo de la batería, no de la librería |
| 20 | PC → `/dev/ttyUSB3` → Nano (SoftwareSerial 8N1) | 43/51 | los 8 fallos son de **mi** batería; la librería respondió bien las 1000 de 1000 |
| 21 | batería del editor, Nano | 15/17 | fallo de la batería, no de la librería |
| 30 | ESP32-WROOM | no corrió | la placa tiene el cliente TLS |

Todo lo que es conformidad con el protocolo pasó en las dos placas: lecturas y límites,
excepciones 01/02/03, eco de FC05/06/15/16/22, FC23 (escribe y después lee), escritura
rechazada sin cambios parciales, silencio ante otra unidad, CRC malo y lectura por difusión,
excepción 0A de la pasarela para una unidad sin ruta, identificadores de transacción con
4 pedidos juntos y con dos conexiones a la vez, recuperación después de tramas rotas, ruido
y trama de 300 bytes.

## 2. Hallazgos reales

### B-1 (medio): la pasarela pierde cerca de 1 pedido cada 1000

En las dos pasadas, un pedido de los 1000 volvió con excepción 0B (el esclavo no respondió)
después de unos 548 ms:

- Pasada 1: `FC16` en la dirección 0. El F411 **sí ejecutó** la escritura: las lecturas
  siguientes devuelven el valor nuevo (`5EAB`). Se perdió la respuesta, no el pedido.
- Pasada 2: `FC03` en la dirección 1, mismo síntoma.

La respuesta 0B es la correcta según la especificación; el defecto es la pérdida. Un maestro
que recibe 0B por una escritura la da por no hecha, y acá quedó hecha.

Causa probable, sin confirmar: el defecto R8-1 del informe de recepción RTU de hoy. En el
ESP32 la tarea `loop()` comparte procesador con WiFi; si se demora más de 1,7 ms mientras
llega la respuesta del F411 a 9600, la librería ve un hueco falso y descarta la trama. Para
confirmarlo hacen falta los contadores `framingErrors` y `crcErrors` del puerto RTU del S3
antes y después de una corrida (consola `/dev/ttyACM1`), y repetir con la corrección aplicada.

Otros 5 pedidos tardaron entre 130 y 196 ms contra una mediana de 78 ms. No fallaron.

### B-2 (bajo, intermitente): la pasarela cortó una conexión con una trama en dos partes

En la pasada 1, una trama TCP enviada en dos partes con 200 ms de separación terminó con la
conexión cortada por la pasarela. En la pasada 2 la misma prueba pasó. TCP permite partir
una trama, y el tiempo límite por defecto de la librería es 1000 ms. El corte ocurrió justo
después de tres conexiones con cabecera inválida que la pasarela cerró; sospecho del manejo
de ranuras de conexión, pero con el firmware fuera del repositorio no lo puedo afirmar.

### B-3 (observación): 78 ms por pedido a través de la pasarela

A 9600 el pedido y la respuesta ocupan unos 17 ms de línea. El resto, unos 60 ms, es espera
dentro de la pasarela y el esclavo. En el Nano directo el mismo pedido tarda 24 ms. No es un
error; es margen de mejora para medir después de corregir R8-1.

## 3. Fallos que no son de la librería

- **Mi batería en el Nano (8 fallos).** El firmware del Nano tiene en el registro 7 un
  contador que avanza solo. Mi batería lo usaba para verificar escrituras y contó cada avance
  como "escritura ajena aplicada" (70 avisos) y como error del soak (72 lecturas, todas del
  registro 7). Ninguna trama ajena se aplicó: el valor ajeno era `0063` y nunca apareció.
  Corregido: la batería ahora detecta al inicio los registros que cambian solos y no los usa.
- **Baterías del editor (pasos 12 y 21).** Esperan los valores de arranque y encuentran los
  que dejó una batería anterior (`7788` en el registro 1 del F411; `5A5A` y bobinas `4D` en el
  Nano). Deben guardar y restaurar, o escribir antes de comparar.
- **`run_bench.sh`.** No movía a la carpeta de la corrida los registros de las baterías que
  empezaron en un segundo distinto. Corregido.

## 4. Pedidos

Al editor:

1. Aplicar la corrección de R8-1 (`audits/prototipo-RtuPort-recepcion.diff`) y volver a
   cargar el S3 y el F411. La comprobación es una corrida con 0 excepciones 0B en 2000.
2. Poner en el repositorio los firmware del banco (S3 pasarela, F411, Nano), pedido H-2.
   Sin ellos B-2 no se puede diagnosticar.
3. Hacer que el firmware de la pasarela muestre por consola los contadores del puerto RTU y
   del puerto TCP a pedido.
4. Hacer idempotentes las baterías de `scripts/hw/`.

Al propietario: después de recargar las placas, repetir `bash audits/hw/run_bench.sh`.

## 5. Sin probar todavía

Pin DE con transceptor manual, varios esclavos en un bus, UART de hardware del AVR en 8E1,
ASCII, capa fácil y `PollTable` en placa, ESP32 a más de 57600 con tramas largas (R8-2), TLS.
