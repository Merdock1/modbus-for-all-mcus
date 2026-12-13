# Corrida de conformidad

Qué es esta página: el resultado de correr, en placas reales, las comprobaciones que la
**MODBUS TCP Conformance Test Specification V3.0** le pide a un servidor.  El documento
está en `docs/modbus/`.

Qué no es: un certificado.  La certificación la hace el laboratorio de conformidad de la
Modbus Organization.  Esta es la misma lista de comprobaciones, corrida por el proyecto en
su propio banco, para que cualquiera vea qué se pidió y qué se contestó.

## Qué pide el documento

- Sección 2: la prueba verifica que el servidor responde bien a las funciones que soporta.
  Se confirma el formato de la respuesta; los datos concretos que devuelve, no.
- Sección 9, para cada función de lectura y de escritura: un pedido válido a la primera
  referencia, a la última y al bloque más grande que el dispositivo soporta; después un
  pedido inválido (una cantidad ilegal o una dirección ilegal).  El dispositivo aprueba
  cuando contesta los válidos con la cantidad correcta de referencias y los inválidos con
  el código de excepción correcto.
- Sección 6: el cliente de prueba usa 255 como identificador de unidad.
- La sección 7 lista las demás funciones públicas que un servidor puede soportar.  Para
  esas, el formato de la respuesta se tomó de la Application Protocol Specification V1.1b3.

## Cómo se corrió

| | TCP | RTU |
|---|---|---|
| Placa | ESP32-S3 | STM32F411 |
| Enlace | puerto 502, unidad 255 | 9600 Bps, 8E1, unidad 4 |
| Servidor | `TcpServer` | `RtuPort` |

La misma tabla de 72 casos en las dos.  El documento es de TCP; la corrida RTU aplica los
mismos criterios sobre una línea serie.

El mapa de datos se dimensionó para el pedido más grande que permite la especificación:
2000 bobinas, 2000 entradas discretas, 125 registros holding, 125 registros de entrada, un
archivo de 124 registros y una cola FIFO de 31 valores.

Los pedidos los armó byte por byte un script en una PC, no el cliente de esta librería,
para que un error compartido por cliente y servidor no pudiera esconderse.  En TCP se
comprobó en cada respuesta el identificador de transacción, el identificador de protocolo
0, un largo coherente y el identificador de unidad; en RTU, la unidad, la función y el
CRC.  Antes de contar, cada placa se reinició y se identificó.

## Resultado (TCP 2026-12-13, RTU 2026-12-12)

| FC | Función | ESP32-S3, TCP | STM32F411, RTU |
|---|---|---|---|
| 01 | Read Coils | 5/5 | 5/5 |
| 02 | Read Discrete Inputs | 5/5 | 5/5 |
| 03 | Read Holding Registers | 5/5 | 5/5 |
| 04 | Read Input Registers | 5/5 | 5/5 |
| 05 | Write Single Coil | 5/5 | 5/5 |
| 06 | Write Single Register | 4/4 | 4/4 |
| 07 | Read Exception Status | 0/1 (01) | 1/1 |
| 08 | Diagnostics | 2/2 | 2/2 |
| 11 | Get Comm Event Counter | 0/1 (01) | 1/1 |
| 12 | Get Comm Event Log | 0/1 (01) | 1/1 |
| 15 | Write Multiple Coils | 5/5 | 5/5 |
| 16 | Write Multiple Registers | 5/5 | 5/5 |
| 17 | Report Server ID | 0/1 (01) | 1/1 |
| 20 | Read File Record | 5/5 | 5/5 |
| 21 | Write File Record | 5/5 | 5/5 |
| 22 | Mask Write Register | 3/3 | 3/3 |
| 23 | Read/Write Multiple Registers | 6/6 | 6/6 |
| 24 | Read FIFO Queue | 4/4 | 4/4 |
| 43/14 | Read Device Identification | 4/4 | 4/4 |
| | **Total** | **68/72** (las 4 restantes: excepción 01 a propósito) | **72/72** |

## Qué tener en cuenta al leerlo

- Las funciones 07, 08, 11, 12 y 17 figuran como "Serial Line only" en la Application
  Protocol Specification (6.7 a 6.10 y 6.13).  El documento de conformidad las lista entre
  las funciones públicas y solo prueba la 08 por TCP.  Desde el 2026-12-13 un servidor TCP
  contesta 07, 11, 12 y 17 con la excepción 01; la corrida TCP de ese día da para esas cuatro
  `87 01`, `8B 01`, `8C 01` y `91 01`, que el script cuenta como fallo porque espera una
  respuesta normal.  Son las únicas cuatro: las otras 68 pasan.  La 08 se sigue contestando.
  La columna RTU es la corrida del 2026-12-12; en línea serie nada cambió.
- Se probó una placa de cada tipo, con una compilación de la librería.  Dice que las
  respuestas están bien formadas; no dice nada del comportamiento eléctrico ni de otras
  placas.
- La primera versión del script de prueba informó fallos que eran suyos (comparaba el largo
  MBAP de la respuesta con el del pedido, y esperaba que FC15/FC16 devolvieran el pedido
  entero).  Se corrigió el script; el dispositivo no se tocó.

Ver también `docs/es/TEST_MATRIX.md` para todo lo demás que se probó y lo que no.
