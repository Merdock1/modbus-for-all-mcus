# Presupuesto de RAM en AVR / Arduino Nano

Objetivo: ATmega328P (Arduino Nano/Uno), 2048 B de RAM y 32 KB de flash. Las
cifras salen de `avr-g++ -fstack-usage -fno-lto -Os` con la configuración por
defecto para `__AVR_ATmega328P__`. `scripts/avr_budget.sh` reconstruye las
variantes en CI y falla por encima de 1600 B estáticos o 400 B de peor marco.

## Servidor RTU, una UART

| Elemento | Bytes |
|---|---:|
| RAM estática (`RtuServer` equivalente) | 664 / 2048 |
| RAM libre para pila | 1384 |
| Marco `Pdu::process` | 90 |
| Marco `Server::task` | 6 |
| Marco `RtuPort::parse` | 7 |
| Peor cadena de llamada | 90 |

El servidor no guarda una trama de petición propia: `RtuPort` recibe
directamente en su único `Frame` y `Server` lo procesa **in situ**. Un
`RtuPort::task()` no vuelve a leer mientras `receive()` no haya entregado la
trama pendiente. FC14/15 se compilan fuera por defecto. `RegisterBank` sólo
guarda descriptores de bloque; el ejemplo `RtuServer` con 2 holding + 1 bobina
mide 676 B.

## ASCII, una UART

| Variante | RAM estática |
|---|---:|
| Servidor ASCII | 676 B |
| Cliente ASCII | 991 B |

ASCII se decodifica en streaming sobre un único `Frame`, sin búferes de 512/256
bytes. El CR sólo se acepta inmediatamente antes del delimitador final.

## Cliente RTU, una UART

| Elemento | Bytes |
|---|---:|
| RAM estática (`RtuClient` equivalente) | 979 / 2048 |
| RAM libre para pila | 1069 |
| Marco `Client::task` | 36 |
| Marco `Client::submit` | 27 |
| Marco `RtuPort::parse` | 7 |

El cliente guarda sólo una trama de petición; las respuestas se procesan en la
trama del puerto. Cabe con más margen que antes, pero no agregues búferes
grandes en el camino del cliente.

Los ejemplos educativos `RtuClient`/`AsciiClient` añaden temporizador de sondeo
y LED de resultado: 984 B y 996 B. La tabla anterior es el programa mínimo del
presupuesto.

## Configuración

Se puede sobrescribir en el build o antes de incluir la librería:

```cpp
#define MODBUS_MAX_PENDING 2
#define MODBUS_ENABLE_FILE_RECORDS 0
```

Sube los límites en Mega 2560 o en placas de 32 bits. Los ejemplos TCP necesitan
pila de red y no son objetivo del Nano; TLS es físicamente inviable en AVR de
8 bits.

## Por qué estos valores

El ATmega328P tiene 2048 B. Un banco de 128 valores consumiría 768 B y no
dejaría espacio útil al sketch. Por eso los ejemplos usan 32 valores,
`MODBUS_MAX_PENDING=2` y compilan fuera FC14/15, FC08 y FC2B. Si la aplicación
reactiva un grupo opcional, el compilador emite `#warning` y la RAM pasa a ser
responsabilidad del usuario.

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
(o usar una propiedad de build que lo defina antes de incluir la librería).
`scripts/avr_budget.sh` compila además un servidor con el interruptor a 0.
