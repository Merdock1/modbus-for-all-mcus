# Presupuesto de RAM en AVR / Arduino Nano

Objetivo: ATmega328P (Arduino Nano/Uno), 2048 B de RAM y 32 KB de flash. Las
cifras salen de `avr-g++ -fstack-usage -fno-lto -Os` con la configuración por
defecto para `__AVR_ATmega328P__`. `scripts/avr_budget.sh` reconstruye las
variantes en CI y falla por encima de 1600 B estáticos o 400 B de peor marco.

## Servidor RTU, una UART

| Elemento | Bytes |
|---|---:|
| RAM estática (`RtuServer` equivalente) | 666 / 2048 |
| RAM libre para pila | 1380 |
| Marco `Pdu::process` | 90 |
| Marco `Server::task` | 6 |
| Marco `RtuPort::parse` | 7 |
| Peor cadena de llamada | 90 |

El servidor no guarda una trama de petición propia: `RtuPort` recibe
directamente en su único `Frame` y `Server` lo procesa **in situ**. Un
`RtuPort::task()` no vuelve a leer mientras `receive()` no haya entregado la
trama pendiente. FC 20/21 (0x14/0x15) se compilan fuera por defecto. `RegisterBank` sólo
guarda descriptores de bloque; los ejemplos usan un arreglo de 32 registros holding. La cifra de arriba (666 B) es la que mide CI:
`scripts/avr_budget.sh`, con un registro holding.

## ASCII, una UART

| Variante | RAM estática |
|---|---:|
| Servidor ASCII | 677 B |
| Cliente ASCII | 995 B |

ASCII se decodifica en streaming sobre un único `Frame`, sin búferes de 512/256
bytes. El CR sólo se acepta inmediatamente antes del delimitador final.

## Cliente RTU, una UART

| Elemento | Bytes |
|---|---:|
| RAM estática (`RtuClient` equivalente) | 984 / 2048 |
| RAM libre para pila | 1065 |
| Marco `Client::task` | 36 |
| Marco `Client::submit` | 27 |
| Marco `RtuPort::parse` | 7 |

El cliente guarda sólo una trama de petición; las respuestas se procesan en la
trama del puerto. Cabe con más margen que antes, pero no agregues búferes
grandes en el camino del cliente.

Los ejemplos educativos `RtuClient`/`AsciiClient` añaden temporizador de sondeo
y LED de resultado: 988 B y 999 B (Nano, 2026-12-12). La tabla anterior es el programa mínimo del
presupuesto.

## Configuración

Los grupos opcionales se eligen con macros, y esas macros tienen que llegar a **todas las
unidades de compilación de la librería**, no sólo al sketch.  Un `#define` arriba del sketch
**no funciona**: los `.cpp` de la librería se compilan aparte y nunca lo ven, así que el sketch y
la librería quedan con definiciones distintas de la misma clase.  Medido en un Uno, definiendo
`MODBUS_ENABLE_DIAGNOSTICS 1` sólo en el sketch:

| Dónde se define la macro | `sizeof(modbus::Server)` en el sketch | en la librería |
|---|---|---|
| en ningún lado | 82 B | 82 B |
| sólo en el sketch | **147 B** | 82 B |

La función sigue apagada y el sketch reserva RAM de más.  En el otro sentido -- `#define
MODBUS_ENABLE_DIAGNOSTICS 0` en un sketch de 32 bits -- el sketch reserva menos de lo que la
librería escribe, y eso es corrupción de memoria.

Desde el 2026-12-11 ese error ya no compila.  `modbus::Server` vive en un espacio de nombres
en línea cuyo nombre sale de las opciones, así que un sketch compilado con valores distintos de
los de la librería le pide al enlazador una clase que la librería no tiene.  Desde el
2026-12-12 pasa lo mismo con los tamaños que definen la forma de una clase
(`MODBUS_MAX_PENDING`, `MODBUS_EASY_POLLS`, `MODBUS_MAX_ROUTES`, `MODBUS_MAX_SLAVES`,
`MODBUS_GATEWAY_PENDING`) y con `MODBUS_RTU_BACKGROUND_TX`; `RtuPort`, `Client`, `PollTable`,
`Gateway` y `Aggregator` están en el mismo espacio de nombres.  Ponelos como números simples
(`8`, no `(4 * 2)`), porque pasan a ser parte de un nombre:

```
undefined reference to `modbus::cfg_fr0_id0_dg1_ow1_bt0_mp2_ep4_mr4_ms4_gp2::Server::Server(...)'
```

El nombre se lee: archivos (file records), identificación (device id), diagnósticos, aviso de
escritura (on-write), transmisión RTU en segundo plano, pedidos pendientes, líneas de la capa
fácil, rutas, esclavos agregados y pedidos de la pasarela.  Acá el sketch dice diagnósticos = 1 y la librería se compiló con 0.  El
arreglo es pasar la macro a la compilación, como se indica abajo.  El espacio de nombres es sólo
un nombre: no cuesta RAM ni flash (medido en un Uno: 694 B y 11 296 B antes y después).

Poné las macros donde el build las vea.  Probado con el ejemplo `RtuServer` en un Arduino Nano:
con la opción puesta así, FC 08 subfunción 00 contesta con eco; sin ella, contesta excepción 01.

| Herramienta | Qué escribir |
|---|---|
| PlatformIO | `build_flags = -DMODBUS_ENABLE_DIAGNOSTICS=1` |
| arduino-cli | `--build-property "compiler.cpp.extra_flags=-DMODBUS_ENABLE_DIAGNOSTICS=1"` |
| IDE de Arduino | un archivo `build_opt.h` al lado del sketch con `-DMODBUS_ENABLE_DIAGNOSTICS=1` (IDE 1.8.13 o posterior) |

Las opciones y lo que cuesta cada una están en las tablas de arriba y en [API.md](API.md).

Sube los límites en Mega 2560 o en placas de 32 bits. Los ejemplos TCP necesitan
pila de red y no son objetivo del Nano; TLS es físicamente inviable en AVR de
8 bits.

## Por qué estos valores

El ATmega328P tiene 2048 B. Un banco de 128 valores consumiría 768 B y no
dejaría espacio útil al sketch. Por eso los ejemplos usan 32 valores,
`MODBUS_MAX_PENDING=2` y compilan fuera FC 20/21 (0x14/0x15), FC 08 y FC 43 (0x2B). Si la aplicación
reactiva un grupo opcional, el compilador emite `#warning` y la RAM pasa a ser
responsabilidad del usuario.

## Capa fácil y registros con nombre (2026-12-03, Uno)

| Sketch | RAM | Flash |
|---|---:|---:|
| `RtuServer` con registros con nombre | 680 B | 10994 B |
| `RtuServerOnWrite` | 682 B | — |
| `EasyRtuSlave` (`ModbusEasy.h`) | 700 B | 11162 B |
| `EasyRtuMaster` (tabla de 4 líneas) | 1099 B | 13596 B |
| `EasyRtuSlave` en Blue Pill | 1876 B | 22668 B |

Medido de nuevo el 2026-12-12, después de alinear el par y de darle al maestro el comando
confirmado con reintentos: `EasyRtuSlave` 704 B / 11340 B, `EasyRtuMaster` 1076 B /
14228 B en un Uno.

- Una referencia con nombre (`uint16_t& x = arr[N];`) cuesta **0 B**.
- Un `modbus::Coil` cuesta **2 B** de RAM cada uno.
- El esclavo fácil cuesta **20 B** más que `RtuServer` (el límite de la
  instrucción era 24 B). Una línea de sondeo cuesta unos 32 B en este ejemplo
  (tabla de 4 líneas + estado por línea).
- `MODBUS_EASY_POLLS` y `MODBUS_EASY_BLOCKS` dimensionan la tabla y los bloques;
  bajarlos a 2 ahorra RAM en un Nano.

## Textos de diagnóstico (F-1)

`modbus::toString()` devuelve `modbus::Text`: en AVR los literales quedan en
flash (`F()`), así que leer un diagnóstico no copia nada a RAM.

| Programa en Uno | RAM |
|---|---:|
| Sketch mínimo | 11 B |
| El mismo sketch llamando a `toString()` | 12 B |

Diferencia medida: **1 B**. `scripts/avr_budget.sh` impone un límite de 16 B, así
que una regresión que copie las cadenas (lo que pasa si el sketch las envuelve
en `String`) rompe CI. En AVR, `Serial.print(toString(r))` **sí** construye un
`String` (unos 177 B de RAM en ese mismo sketch): imprime a través de un
`modbus::Text` o no metas el resultado en `String`.

## Coste de `onWrite` y su interruptor

El aviso de escritura del maestro está activado por defecto en todas las placas.
En un Arduino Uno con `RtuServer`:

| `MODBUS_ENABLE_ON_WRITE` | RAM | Flash |
|---|---:|---:|
| `1` (por defecto) | 676 B | 10670 B |
| `0` | 672 B | 10440 B |

El coste es **4 B de RAM y 230 B de flash**. Con `0` no se compilan typedef,
puntero, contexto ni llamada; los tamaños vuelven a los valores anteriores y
`Server::onWrite` no existe (usarlo da error de compilación).

Desactivarlo con PlatformIO:

```ini
build_flags = -DMODBUS_ENABLE_ON_WRITE=0
```

En Arduino IDE, editar `src/modbus/Config.h` y poner el valor por defecto a 0
(o un `build_opt.h` al lado del sketch con `-DMODBUS_ENABLE_ON_WRITE=0`).
`scripts/avr_budget.sh` compila además un servidor con el interruptor a 0.

## Hasta qué velocidad llega SoftwareSerial (medido el 2026-12-12)

SoftwareSerial es 8N1, fuera de MODBUS over Serial Line V1.02, 2.5.1 (8E1, u 8N2 sin
paridad): sirve para banco y para aprender, ver [PINS.md](PINS.md).

Un Nano con el módulo RS-485 por SoftwareSerial, consultas FC03 una detrás de otra, 200 a cada
velocidad: sin errores a 9600, 19200, 38400 y 57600 baudios; a 115200 fallaron 6 de las 200.
Tomá 57600 como techo para un bus sobre SoftwareSerial.  El UART por hardware no tiene ese
límite: la misma prueba en un STM32F411 y en un ESP32-S3 dio 200 de 200 hasta 115200.

## Toda la tabla de funciones en un Nano real (medido el 2026-12-11)

El ejemplo `ServerAllFunctions`, en un Nano con un módulo RS-485 por SoftwareSerial, respondió
una batería de tramas armadas a mano que cubre todos los códigos de función públicos.  Tres
compilaciones:

| Compilación | RAM estática | Flash | RAM libre al arrancar | RAM libre mínima durante la batería |
|---|---|---|---|---|
| por defecto (grupos opcionales apagados) | 780 B | 12 064 B | no medida | no medida |
| + `MODBUS_ENABLE_DIAGNOSTICS` + `MODBUS_ENABLE_DEVICE_ID` | 873 B | 13 488 B | no medida | no medida |
| + `MODBUS_ENABLE_FILE_RECORDS` (las tres) | 907 B | 14 924 B | 1045 B | **519 B** |

O sea que los registros de archivo sí entran en una placa de 2 KB: responder un pedido de
archivo ocupa unos 526 B de pila, y en el momento más ajustado quedan 519 B libres.  Eso es con
un sketch mínimo.  La RAM que use tu propio programa sale de esos 519 B, así que medí antes de
confiar en eso.
