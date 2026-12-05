# El banco: placas, cableado y cómo reproducir una corrida

Cómo es el hardware en la máquina de pruebas, para que cualquier medición de este
repositorio se pueda repetir o discutir.  Las mediciones están en
`scripts/hw/README.md`; este archivo es el montaje.

## Placas

| Placa | MCU | Interfaz Modbus | Consola |
|---|---|---|---|
| Arduino Nano | ATmega328P, 2 KB de RAM | UART de hardware D0/D1 **o** SoftwareSerial D2/D3 | el puente USB (CH340) |
| ESP32-WROOM-32 | Xtensa LX6 | UART1, GPIO16 (RX) / GPIO17 (TX) | CP2102 por USB, `Serial` |
| ESP32-S3 DevKitC-1 | Xtensa LX7 | UART1, GPIO16/17, detrás de un transceptor RS-485 | el puerto CH340 "COM" |
| STM32F411 Black Pill | Cortex-M4, 128 KB de RAM | Serial2, A2 (TX) / A3 (RX) | USB CDC |

El banco usa transceptores **XY-K485**: conmutan la dirección solos, así que los
sketches pasan `dePin = -1`.  Un MAX485 clásico con pin DE no forma parte de este
montaje y sigue sin probarse.

## Cableado

```
ESP32-S3 (pasarela)           par RS-485            STM32F411 (esclavo)
  GPIO17 (TX) ──▶ DI ─┐                                ┌─ RO ◀── A3 (RX)
  GPIO16 (RX) ◀── RO ─┴── A/B, 9600 8E1, unidad 1 ─────┴─ DI ◀── A2 (TX)
  WiFi :502 ◀── el PC

Arduino Nano (esclavo; su propio USB es el bus con nano_slave_hw)
  D1 (TX) ──▶ RX del adaptador   D0 (RX) ◀── TX del adaptador   GND ── GND

ESP32-WROOM (esclavo)
  GPIO17 (TX) ──▶ RX del adaptador   GPIO16 (RX) ◀── TX del adaptador   GND ── GND
```

Todo va a 9600 8E1 en el lado RS-485 y 8N1 en SoftwareSerial, que no admite
paridad.  Los cables son cortos: una trama partida o un byte corrompido en este
banco es un problema de cableado o de compilación, no de longitud de línea.

## Política: cada firmware identifica su placa

**Cada firmware del banco debe decir qué placa es, en dos sitios.**  Es una regla
de trabajo, no una sugerencia: un registro o una captura tiene que poder leerse
solo, y un mapa de registros no es una identidad.  El ESP32-WROOM y el STM32F411
empiezan su bloque de holding en 0x1000, y distinguirlos solo por el mapa costó
horas persiguiendo una pasarela "rota" que era otra placa en el adaptador
equivocado.

| Sitio | Qué | Ejemplo |
|---|---|---|
| **Registro 0 de holding** | `0xB0xx`, el byte bajo nombra la placa | `0xB004` = STM32F411 |
| **Consola** | cada línea empieza con la etiqueta de la placa | `[F411] req=4901 resp=4901` |

Los códigos viven en una sola cabecera, `scripts/hw/firmware/board_id.h`, y
`whois.py` imprime la identidad de cada puerto serie y de la pasarela.

### Añadir una placa

1. Toma el siguiente código libre (0x05..0x07 están libres) y añádelo a `board_id.h`.
2. Tras rellenar el mapa, `hr[0] = boardId(MODBUS_BOARD_<PLACA>);`
3. Imprime `BOARD_TAG` antes de cada línea de consola.
4. Ninguna herramienta debe sobrescribir HR0; las baterías lo dejan y lo reportan.

Una corrida del banco que no puede decir qué placa respondió no es una medición.

## Qué placa respondió

Dos placas se confundían antes (WROOM y F411 empiezan su mapa en 0x1000), lo que
costó horas.  Ahora cada firmware del banco publica su identidad:

| HR0 | Placa | Etiqueta en consola |
|---|---|---|
| `0xB001` | Arduino Nano | `[NANO]`, `[NANO-HW]` |
| `0xB002` | ESP32-WROOM | `[WROOM]` |
| `0xB003` | ESP32-S3 | `[S3-GW]` |
| `0xB004` | STM32F411 | `[F411]` |
| `0xB008` | cualquier sketch `*_maxregs` | `[MAXREGS]` |

```bash
python3 scripts/hw/whois.py --tcp 192.168.1.23
```

muestra, para cada puerto serie y para la pasarela, qué placa respondió.

## Grabar y leer las placas

| Placa | Cómo se graba | Nota |
|---|---|---|
| Nano | USB, `avrdude` desde PlatformIO | reconectar el adaptador después de grabar |
| WROOM / S3 | USB | la pasarela del S3 además responde `s` en su consola con sus contadores |
| F411 | **DFU**: BOOT0 + NRST y `pio run -t upload` | la placa debe ir **directa al PC**; el puerto del hub la suelta con `error -71` |

Reproducir una batería:

```bash
bash scripts/hw/set_clock.sh                  # sólo para el sketch TLS
cd scripts/hw/firmware/<placa> && ~/.platformio/penv/bin/pio run -t upload
python3 scripts/hw/whois.py --tcp 192.168.1.23
python3 scripts/hw/battery_rtu_slave.py /dev/ttyUSB1 --board wroom --parity even
WROOM_PORT=/dev/ttyUSB1 bash audits/hw/run_bench.sh
```

## Trampas que costaron tiempo en este banco

- **Los adaptadores se mueven.**  Mapéalos con `whois.py` antes de creer una
  falla; una pasarela que responde `0x0B` a los 500 ms es el lado RTU
  desconectado, no un defecto.
- **Un binario viejo parece un enlace roto.**  Una pasarela se grabó con una
  mezcla de opciones; recompilar con `rm -rf .pio/build/<env>` convirtió un 25 %
  de pérdidas en 0 en 4781 peticiones.
- **El Nano necesita tiempo tras un reset.**  Preguntar 0,5 s después responde 5
  de 6; esperar 5 s responde 6 de 6.
- **El USB del Nano es la línea Modbus** cuando corre `nano_slave_hw`: no hay
  consola.
- **TLS entrante necesita una regla de firewall** en el PC (`ufw` descarta lo
  entrante por defecto) y el puerto debe ser mayor de 1024 salvo que se ejecute
  como root.
- **Dos maestros en el mismo par corrompen las tramas.**  No sondees un bus
  RS-485 desde un adaptador mientras la pasarela también lo está manejando.

## Lo que no está en el banco

Un ESP8266, un shield Ethernet, un MAX485 clásico con DE, una tirada larga de
RS-485 y un servidor TLS en placa.  Las filas 8-12 de `docs/TEST_MATRIX.md` los
necesitan.
