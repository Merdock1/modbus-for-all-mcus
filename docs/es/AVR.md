# Presupuesto de RAM en AVR / Arduino Nano

Objetivo: ATmega328P, 2048 B de RAM, 32 KB de flash.

| Objetivo | RAM estática | Pila peor caso | Estado |
|---|---:|---:|---|
| Servidor RTU | 664 / 2048 B | 90 B | entra |
| Cliente RTU | 979 / 2048 B | 36 B | entra |
| Servidor ASCII | 663 / 2048 B | 90 B | entra |
| Cliente ASCII | 990 / 2048 B | 36 B | entra |

El presupuesto interno (banco de 1 registro) mide 652 B para el servidor RTU.
`Pdu::process` bajó de 273 B a 90 B de pila al escribir FC11 directamente en la
trama y validar las escrituras sin búferes temporales grandes.  El servidor ya
no guarda una trama propia: procesa la del puerto in situ; el cliente guarda
sólo la petición.

Configuración AVR por defecto:

```cpp
MODBUS_MAX_PENDING = 2
MODBUS_ENABLE_FILE_RECORDS = 0
MODBUS_ENABLE_DEVICE_ID = 0
MODBUS_ENABLE_DIAGNOSTICS = 0
```

Los ejemplos RTU y ASCII compilan para `nanoatmega328`, `uno` y Blue Pill. TCP/TLS
no son el objetivo del Nano; TLS no es viable en 8 bits.
