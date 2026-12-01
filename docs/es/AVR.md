# Presupuesto de RAM en AVR / Arduino Nano

Objetivo: ATmega328P, 2048 B de RAM, 32 KB de flash.

| Objetivo | RAM estática | Pila peor caso | Estado |
|---|---:|---:|---|
| Servidor RTU | 1286 / 2048 B | 318 B | entra |
| Cliente RTU | 1450 / 2048 B | 30 B | entra |

Configuración AVR por defecto:

```cpp
MODBUS_MAX_REGISTERS = 32
MODBUS_MAX_PENDING = 4
MODBUS_ENABLE_FILE_RECORDS = 0
```

Los ejemplos `RtuServer` y `RtuClient` compilan para `nanoatmega328`, `uno` y
Blue Pill. TCP/TLS/ASCII no son el objetivo del Nano; ASCII tiene un costo de
RAM adicional y TLS no es viable en 8 bits.
