# Presupuesto de RAM en AVR / Arduino Nano

Objetivo: ATmega328P, 2048 B de RAM, 32 KB de flash.

| Objetivo | RAM estática | Pila peor caso | Estado |
|---|---:|---:|---|
| Servidor RTU | 1144 / 2048 B | 318 B | entra |
| Cliente RTU | 1470 / 2048 B | 39 B | entra |
| Servidor ASCII | 908 / 2048 B | — | entra |
| Cliente ASCII | 1234 / 2048 B | — | entra |

Configuración AVR por defecto:

```cpp
MODBUS_MAX_PENDING = 2
MODBUS_ENABLE_FILE_RECORDS = 0
MODBUS_ENABLE_DEVICE_ID = 0
MODBUS_ENABLE_DIAGNOSTICS = 0
```

Los ejemplos RTU y ASCII compilan para `nanoatmega328`, `uno` y Blue Pill. TCP/TLS
no son el objetivo del Nano; TLS no es viable en 8 bits.
