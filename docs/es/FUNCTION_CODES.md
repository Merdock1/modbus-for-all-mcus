# Los códigos de función de Modbus, uno por uno

Una página para quien se encuentra con Modbus por primera vez.  Dice qué hace cada función,
muestra los bytes que viajan y nombra la llamada que la envía desde esta librería.  Cada
ejemplo de abajo es el que trae impreso el documento oficial, *MODBUS Application Protocol
Specification V1.1b3* (`docs/modbus/modbusprotocolspecification.pdf`), con su número de
sección, para leer los dos lado a lado.

En inglés: [../FUNCTION_CODES.md](../FUNCTION_CODES.md).

## Cuatro tablas y una sola forma de mensaje

Un dispositivo Modbus muestra sus datos como cuatro tablas (especificación, sección 4.3):

| Tabla | Un elemento es | El maestro puede | Se lee con | Se escribe con |
|---|---|---|---|---|
| Bobinas (coils) | 1 bit | leer y escribir | 01 | 05, 15 |
| Entradas discretas | 1 bit | leer | 02 | — |
| Registros de retención (holding) | 16 bits | leer y escribir | 03 | 06, 16, 22, 23 |
| Registros de entrada | 16 bits | leer | 04 | — |

Todo pedido es **un byte de función seguido de datos**; ese par es la PDU.  La respuesta
repite el byte de función y trae el resultado.  Lo que rodea a la PDU depende del medio:

- RTU: `dirección` + PDU + `CRC` (2 bytes), con las tramas separadas por silencio.
- ASCII: `:` + dirección y PDU escritas como texto hexadecimal + `LRC` + CR LF.
- TCP: una cabecera MBAP de 7 bytes (transacción, protocolo 0, largo, unidad) + PDU.  Sin CRC.

Tres cosas en las que casi todos tropiezan una vez:

1. **Las direcciones del mensaje empiezan en 0.**  El elemento al que la gente llama
   "registro 108" viaja como 107 (`00 6B`).  Los ejemplos de la especificación están escritos
   así, y los de acá también.
2. **Los valores de 16 bits van con el byte alto primero.**  `02 2B` es 0x022B = 555.
3. **Los bits se empaquetan con el más bajo primero.**  En un byte de estados de bobinas, la
   primera bobina pedida es el bit 0.

## Cuando el esclavo dice que no: las excepciones

Si un pedido llega entero pero no se puede cumplir, el esclavo contesta con el byte de función
más 0x80 y un código de excepción (especificación, sección 7):

| Código | Nombre | Causa típica |
|---|---|---|
| 01 | Función ilegal | El dispositivo no implementa esa función |
| 02 | Dirección de datos ilegal | Alguna dirección del pedido no existe en el dispositivo |
| 03 | Valor de datos ilegal | Una cantidad fuera de rango, o un pedido mal formado |
| 04 | Falla del dispositivo servidor | El dispositivo falló al hacerlo |
| 05 | Acuse | Aceptado, pero va a tardar mucho |
| 06 | Dispositivo servidor ocupado | Probá de nuevo más tarde |
| 08 | Error de paridad de memoria | Sólo con registros de archivo (20 y 21) |
| 0A | Ruta de pasarela no disponible | Una pasarela no tiene camino a esa unidad |
| 0B | El destino de la pasarela no respondió | Una pasarela preguntó y nadie contestó |

Ejemplo: leer una bobina que no existe.  Pedido `01 04 A1 00 01`, respuesta `81 02`.

Un pedido que llega **dañado** (CRC o LRC malo, paridad equivocada) no recibe ninguna
respuesta: el maestro se entera por su tiempo de espera.  Una **difusión** (dirección 0 en una
línea serie) se obedece y nunca se contesta.

## Lectura

### 01 (0x01) Leer bobinas — sección 6.1

Lee de 1 a 2000 bobinas.  Pedido: función, dirección inicial (2 bytes), cantidad (2 bytes).
Respuesta: función, cantidad de bytes, y los estados, ocho por byte.

Leer las bobinas 20–38:

    pedido     01 00 13 00 13
    respuesta  01 03 CD 6B 05

`CD` = 1100 1101 son las bobinas 27…20, la más baja en el bit 0.  En esta librería:
`readCoils`.

### 02 (0x02) Leer entradas discretas — sección 6.2

Lo mismo para los bits de sólo lectura.  De 1 a 2000.

Leer las entradas 197–218:

    pedido     02 00 C4 00 16
    respuesta  02 03 AC DB 35

En esta librería: `readDiscreteInputs`.

### 03 (0x03) Leer registros de retención — sección 6.3

Lee de 1 a 125 registros.  La respuesta trae dos bytes por registro.

Leer los registros 108–110:

    pedido     03 00 6B 00 03
    respuesta  03 06 02 2B 00 00 00 64

El registro 108 vale 0x022B (555), el 109 vale 0 y el 110 vale 0x0064 (100).  En esta
librería: `readHolding`.

### 04 (0x04) Leer registros de entrada — sección 6.4

Lo mismo para los registros de sólo lectura.  De 1 a 125.

Leer el registro de entrada 9:

    pedido     04 00 08 00 01
    respuesta  04 02 00 0A

En esta librería: `readInputRegisters`.

## Escritura

### 05 (0x05) Escribir una bobina — sección 6.5

El valor es `FF 00` para encender y `00 00` para apagar; cualquier otro es excepción 03.  La
respuesta es un eco del pedido.

Encender la bobina 173:

    pedido     05 00 AC FF 00
    respuesta  05 00 AC FF 00

En esta librería: `writeCoil`.

### 06 (0x06) Escribir un registro — sección 6.6

La respuesta es un eco del pedido.

Escribir 0x0003 en el registro 2:

    pedido     06 00 01 00 03
    respuesta  06 00 01 00 03

En esta librería: `writeSingle`.

### 15 (0x0F) Escribir varias bobinas — sección 6.11

Escribe de 1 a 1968 bobinas.  Pedido: función, dirección inicial, cantidad, cantidad de
bytes, los bits.  La respuesta repite la dirección y la cantidad.

Escribir 10 bobinas a partir de la 20:

    pedido     0F 00 13 00 0A 02 CD 01
    respuesta  0F 00 13 00 0A

En esta librería: `writeCoils`.

### 16 (0x10) Escribir varios registros — sección 6.12

Escribe de 1 a 123 registros.

Escribir 0x000A y 0x0102 a partir del registro 2:

    pedido     10 00 01 00 02 04 00 0A 01 02
    respuesta  10 00 01 00 02

En esta librería: `writeHolding`.

### 22 (0x16) Escritura con máscara — sección 6.16

Cambia algunos bits de un registro y deja los demás como están, en un solo mensaje:
`resultado = (actual AND máscara_and) OR (máscara_or AND NOT máscara_and)`.

Registro 5, máscara AND 0x00F2, máscara OR 0x0025:

    pedido     16 00 04 00 F2 00 25
    respuesta  16 00 04 00 F2 00 25

Si el registro valía 0x12 ahora vale 0x17.  En esta librería: `maskWrite`.

### 23 (0x17) Leer y escribir varios registros — sección 6.17

Un solo mensaje que escribe hasta 121 registros y lee hasta 125.  **Primero se hace la
escritura** y después la lectura, así que leer los registros recién escritos devuelve los
valores nuevos.  En esta librería: `readWriteHolding`.

## Diagnóstico e identificación

La especificación marca cinco de éstas como "(Serial Line only)" en sus títulos: 07, 08, 11,
12 y 17.  El documento oficial *MODBUS TCP Conformance Test Specification V3.0* las lista entre
los códigos de función públicos, pero solo prueba la 08 por TCP (y además contempla equipos
serie a los que se llega por una pasarela).  Esta librería sigue a la Application Protocol: por
TCP el servidor contesta 07, 11, 12 y 17 con la excepción 01 y contesta la 08; en línea serie
contesta las cinco.  Una pasarela las sigue reenviando a sus esclavos serie.

### 07 (0x07) Leer el estado de excepción — sección 6.7

Devuelve ocho bits cuyo significado decide el dispositivo.  Pedido `07`, respuesta `07 6D` en
el ejemplo de la especificación.  En esta librería el sketch entrega ese byte por un gancho;
sin él, el esclavo contesta excepción 01.  Llamada del maestro: `readExceptionStatus`.

### 08 (0x08) Diagnóstico — sección 6.8

Una familia de subfunciones para revisar la línea misma: la 00 devuelve lo que se le manda,
la 01 reinicia el puerto de comunicaciones, la 04 pone al esclavo en modo sólo escucha, la 10
borra los contadores, y de la 11 a la 18 los leen.

Eco de `A5 37`:

    pedido     08 00 00 A5 37
    respuesta  08 00 00 A5 37

En esta librería es una opción de compilación, `MODBUS_ENABLE_DIAGNOSTICS`, apagada en las
placas con 2 KB de RAM; un esclavo compilado sin ella contesta excepción 01.  Llamada del
maestro: `diagnostics`.

### 11 (0x0B) Contador de eventos y 12 (0x0C) Registro de eventos — secciones 6.9, 6.10

Una palabra de estado y la cuenta de mensajes completados con éxito; la función 12 agrega los
últimos eventos, hasta 64.  La misma opción de compilación que la función 08.  Llamadas del
maestro: `readCommEventCounter`, `readCommEventLog`.

### 17 (0x11) Informar la identificación del servidor — sección 6.13

El dispositivo se describe a sí mismo: bytes a su elección y un indicador de marcha, `FF` para
encendido y `00` para apagado.  El sketch los entrega por un gancho.  Llamada del maestro:
`reportServerId`.

### 43 / 14 (0x2B / 0x0E) Leer la identificación del dispositivo — sección 6.21

Nombre del fabricante, código de producto y revisión como texto, más objetos opcionales.
Viaja dentro de la función 43, con el byte de tipo 0x0E.  Opción de compilación
`MODBUS_ENABLE_DEVICE_ID` y un gancho.  Llamada del maestro: `readDeviceId`.  El otro uso de
la función 43, tipo 0x0D (CANopen), no está implementado y contesta excepción 01.

## Archivos y colas

### 20 (0x14) Leer registro de archivo y 21 (0x15) Escribir registro de archivo — secciones 6.14, 6.15

Un "archivo" es un bloque de hasta 10 000 registros de 16 bits cada uno, para datos que no
entran en las cuatro tablas.  Un pedido puede llevar varios grupos, cada uno con tipo de
referencia 6, número de archivo, número de registro y largo.  Un tipo de referencia distinto
de 6 es excepción 02.  Opción de compilación `MODBUS_ENABLE_FILE_RECORDS` y ganchos.  Llamadas
del maestro: `readFileRecord`, `writeFileRecord`.

### 24 (0x18) Leer cola FIFO — sección 6.18

Lee una cola de registros sin vaciarla: una cuenta seguida de hasta 31 valores.  Una cola con
más de 31 es excepción 03.  Gancho.  Llamada del maestro: `readFifo`.

## A dónde seguir

- La tabla de qué funciones contesta un esclavo y cuándo: [README](../../README.es.md).
- Un esclavo que las contesta todas: `examples/es/ServidorTodasLasFunciones`.
- Qué significa cada excepción y cada error en la librería: [ERRORS.md](ERRORS.md).
- Los límites y los tiempos que aplica la librería, con la sección de la especificación de
  cada uno: [PROTOCOL.md](PROTOCOL.md).
