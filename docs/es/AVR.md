# Presupuesto de RAM en AVR / Arduino Nano

Objetivo: ATmega328P (Arduino Nano/Uno), 2048 B de RAM y 32 KB de flash. Las
cifras salen de `avr-g++ -fstack-usage -fno-lto -Os` con la configuración por
defecto para `__AVR_ATmega328P__`. `scripts/avr_budget.sh` reconstruye las
variantes en CI y falla por encima de 1600 B estáticos o 400 B de peor marco.

## Servidor RTU, una UART

| Elemento | Bytes |
|---|---:|
| RAM estática (`RtuServer` equivalente) | 660 / 2048 |
| RAM libre para pila | 1388 |
| Marco `Pdu::process` | 90 |
| Marco `Server::task` | 6 |
| Marco `RtuPort::parse` | 7 |
| Peor cadena de llamada | 90 |

El servidor no guarda una trama de petición propia: `RtuPort` recibe
directamente en su único `Frame` y `Server` lo procesa **in situ**. Un
`RtuPort::task()` no vuelve a leer mientras `receive()` no haya entregado la
trama pendiente. FC14/15 se compilan fuera por defecto. `RegisterBank` sólo
guarda descriptores de bloque; el ejemplo `RtuServer` con 2 holding + 1 bobina
mide 672 B.

## ASCII, una UART

| Variante | RAM estática |
|---|---:|
| Servidor ASCII | 672 B |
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
