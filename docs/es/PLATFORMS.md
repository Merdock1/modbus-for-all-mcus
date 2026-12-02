# Plataformas y presupuesto

| Función | Nano/Uno | Mega | STM32/RP2040/SAMD | ESP8266/ESP32 |
|---|---|---|---|---|
| RTU/ASCII | sí | sí | sí | sí |
| TCP | no | con Ethernet | con Ethernet | sí |
| TLS | no | no práctico | según pila | cliente; servidor ESP8266 |
| Holding | 32 | 64 | 128 | 128 |
| FC14/15, FC08, FC2B | fuera | sí | sí | sí |

En 328P se reservan 1293 B para RTU servidor y 1470 B para cliente; ASCII
1057/1234 B. Desactivar funciones avanzadas deja RAM para el sketch; si se
reactivan, el compilador avisa. Ver [`../PLATFORMS.md`](../PLATFORMS.md).
